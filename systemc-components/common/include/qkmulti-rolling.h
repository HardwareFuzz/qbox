/*
 * Copyright (c) 2022-2023 Qualcomm Innovation Center, Inc. All Rights Reserved.
 * Author: GreenSocs 2022
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef QKMULTI_ROLLING_H
#define QKMULTI_ROLLING_H

#ifndef SC_INCLUDE_DYNAMIC_PROCESSES
#define SC_INCLUDE_DYNAMIC_PROCESSES
#endif

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <systemc>

#include <scp/report.h>

#include <qkmulti-quantum.h>
#include <libgsutils.h>

namespace gs {
class tlm_quantumkeeper_multi_rolling : public tlm_quantumkeeper_multi_quantum
{
private:
    async_event m_time_ev;
    sc_core::sc_event m_budget_ev;
    sc_core::sc_time m_next_time;
    std::mutex m_rolling_mutex;
    std::condition_variable m_rolling_cond;
    uint64_t m_eval_seq = 0;
    uint64_t m_positive_budget_seq = 0;
    size_t m_sync_waiters = 0;
    bool m_drained_delta = false;
    bool m_budget_ev_pending = false;

    static bool sim_stopped()
    {
        sc_core::sc_status st = sc_core::sc_get_status();
        return st == sc_core::SC_STOPPED || st == sc_core::SC_END_OF_SIMULATION;
    }

    sc_core::sc_time quantum_budget() const
    {
        sc_core::sc_time quantum = tlm_utils::tlm_quantumkeeper::get_global_quantum();
        sc_core::sc_time next_quantum_boundary = sc_core::sc_time_stamp() + quantum;
        sc_core::sc_time now = get_current_time();
        if (next_quantum_boundary >= now) {
            return next_quantum_boundary - now;
        }
        return sc_core::SC_ZERO_TIME;
    }

    sc_core::sc_time get_next_time(bool allow_delta_yield = true)
    {
        if (status != RUNNING) return sc_core::SC_ZERO_TIME;

        sc_core::sc_time quantum_boundary = quantum_budget();
        if (quantum_boundary == sc_core::SC_ZERO_TIME) {
            return sc_core::SC_ZERO_TIME;
        }
        if (allow_delta_yield && sc_core::sc_pending_activity_at_current_time()) {
            SCP_INFO("Libgssync") << "Pending activity now returning SC_ZERO_TIME";
            return sc_core::SC_ZERO_TIME;
        } else if (sc_core::sc_pending_activity_at_future_time()) {
            sc_core::sc_time next_event = sc_core::sc_time_to_pending_activity();
            if (next_event == sc_core::SC_ZERO_TIME) {
                return quantum_boundary;
            }
            sc_core::sc_time ret = std::min(next_event, quantum_boundary);
            SCP_INFO("Libgssync") << "Pending activity returning " << ret.to_string();
            return ret;
        } else {
            SCP_INFO("Libgssync") << "No pending activity returning quantum boundary " << quantum_boundary.to_string();
            return quantum_boundary;
        }
    }

    void evaluate_on_systemc(bool from_budget_ev)
    {
        std::unique_lock<std::mutex> lock(m_rolling_mutex);
        if (from_budget_ev) {
            m_budget_ev_pending = false;
        }

        sc_core::sc_time qb = quantum_budget();
        bool allow_delta_yield = !(from_budget_ev && m_drained_delta);
        sc_core::sc_time next = get_next_time(allow_delta_yield);
        m_next_time = next;
        ++m_eval_seq;
        if (next > sc_core::SC_ZERO_TIME) {
            m_positive_budget_seq = m_eval_seq;
        }

        if (m_sync_waiters > 0 && status == RUNNING && next == sc_core::SC_ZERO_TIME) {
            if (!m_budget_ev_pending) {
                if (qb > sc_core::SC_ZERO_TIME && !m_drained_delta) {
                    m_drained_delta = true;
                    m_budget_ev_pending = true;
                    m_budget_ev.notify(sc_core::SC_ZERO_TIME);
                } else {
                    m_drained_delta = false;
                    sc_core::sc_time quantum = tlm_utils::tlm_quantumkeeper::get_global_quantum();
                    sc_core::sc_time step = quantum;
                    if (sc_core::sc_pending_activity_at_future_time()) {
                        sc_core::sc_time next_ev = sc_core::sc_time_to_pending_activity();
                        if (next_ev > sc_core::SC_ZERO_TIME && next_ev < step) {
                            step = next_ev;
                        }
                    }
                    if (step > sc_core::SC_ZERO_TIME) {
                        m_budget_ev_pending = true;
                        m_budget_ev.notify(step);
                    }
                }
            }
        } else {
            m_drained_delta = false;
        }

        m_rolling_cond.notify_all();
    }

    void get_time_from_systemc() { evaluate_on_systemc(false); }

    void budget_check_from_systemc() { evaluate_on_systemc(true); }

    virtual sc_core::sc_time time_to_sync() override
    {
        if (is_sysc_thread()) {
            return get_next_time();
        }
        std::unique_lock<std::mutex> lock(m_rolling_mutex);
        if (status != RUNNING || sim_stopped()) {
            return sc_core::SC_ZERO_TIME;
        }
        uint64_t target_seq = m_eval_seq + 1;
        m_time_ev.notify(sc_core::SC_ZERO_TIME);
        while (m_eval_seq < target_seq && status == RUNNING && !sim_stopped()) {
            if (m_rolling_cond.wait_for(lock, std::chrono::milliseconds(10)) == std::cv_status::timeout) {
                if (m_eval_seq < target_seq && status == RUNNING && !sim_stopped()) {
                    m_time_ev.notify(sc_core::SC_ZERO_TIME);
                }
            }
        }
        return (status == RUNNING && !sim_stopped()) ? m_next_time : sc_core::SC_ZERO_TIME;
    }

    virtual void sync() override
    {
        if (is_sysc_thread()) {
            tlm_quantumkeeper_multithread::sync();
            return;
        }
        std::unique_lock<std::mutex> lock(m_rolling_mutex);
        if (status != RUNNING || sim_stopped()) {
            return;
        }
        ++m_sync_waiters;
        uint64_t start_seq = m_eval_seq;
        m_tick.notify(sc_core::SC_ZERO_TIME);
        m_time_ev.notify(sc_core::SC_ZERO_TIME);
        while (status == RUNNING && !sim_stopped() && m_positive_budget_seq <= start_seq &&
               !(m_eval_seq > start_seq &&
                 tlm_utils::tlm_quantumkeeper::get_global_quantum() == sc_core::SC_ZERO_TIME)) {
            if (m_rolling_cond.wait_for(lock, std::chrono::milliseconds(50)) == std::cv_status::timeout) {
                if (status == RUNNING && !sim_stopped()) {
                    m_tick.notify(sc_core::SC_ZERO_TIME);
                    if (!m_budget_ev_pending) {
                        m_time_ev.notify(sc_core::SC_ZERO_TIME);
                    }
                }
            }
        }
        --m_sync_waiters;
    }

    virtual void stop() override
    {
        tlm_quantumkeeper_multithread::stop();
        std::lock_guard<std::mutex> lock(m_rolling_mutex);
        m_rolling_cond.notify_all();
    }

public:
    tlm_quantumkeeper_multi_rolling(): m_time_ev(false)
    {
        sc_core::sc_spawn_options opt;
        opt.spawn_method();
        opt.set_sensitivity(&m_time_ev);
        opt.dont_initialize();
        sc_core::sc_spawn(sc_bind(&tlm_quantumkeeper_multi_rolling::get_time_from_systemc, this), "get_time_from_sysc",
                          &opt);

        sc_core::sc_spawn_options budget_opt;
        budget_opt.spawn_method();
        budget_opt.set_sensitivity(&m_budget_ev);
        budget_opt.dont_initialize();
        sc_core::sc_spawn(sc_bind(&tlm_quantumkeeper_multi_rolling::budget_check_from_systemc, this),
                          "budget_check_from_sysc", &budget_opt);
    }

    virtual ~tlm_quantumkeeper_multi_rolling()
    {
        std::lock_guard<std::mutex> lock(m_rolling_mutex);
        m_rolling_cond.notify_all();
    }
};
} // namespace gs
#endif // QKMULTI_ROLLING_H
