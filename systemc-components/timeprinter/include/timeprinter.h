/*
 * Copyright (c) 2023 Qualcomm Innovation Center, Inc. All Rights Reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef TIMEPRINTER_H
#define TIMEPRINTER_H
#include <chrono>
#include <limits>
#include <systemc>
#include <scp/report.h>
#include <cci_configuration>

#include <module_factory_registery.h>
/**
 * @brief timeprinter: sc_module to print time at regular simulation intervals.
 * This is a simple sc_module which has no IO, and simply emits an 'info' message with the current sc_time and wall
 * clock time every interval_us microsecond. It uses the standard SCP_INFO report mechanism for output.
 *
 * NB to enable output, set the log_level for this module to at least 4
 *
 * @param interval_us
 * The number of microseconds of simulated time between prints
 *
 */
SC_MODULE (timeprinter) {
    SCP_LOGGER();
    cci::cci_param<uint64_t> interval_us;
    SC_CTOR (timeprinter) : interval_us("interval_us",1000000,"Interval between printing in microseconds")
        {
            SC_THREAD(print_time_stamp);
        }

    void print_time_stamp()
    {
        const auto startRT = std::chrono::steady_clock::now();
        const sc_core::sc_time one_us(1, sc_core::SC_US);
        const sc_core::sc_time::value_type max_ticks = sc_core::sc_max_time().value();
        uint64_t us_per_tick = 0;
        if (one_us == sc_core::SC_ZERO_TIME) {
            us_per_tick = 10;
            while (sc_core::sc_time(static_cast<double>(us_per_tick), sc_core::SC_US) == sc_core::SC_ZERO_TIME) {
                if (us_per_tick > std::numeric_limits<uint64_t>::max() / 10) {
                    us_per_tick = 0;
                    break;
                }
                us_per_tick *= 10;
            }
        }

        while (1) {
            const uint64_t period_us = interval_us.get_value();
            if (period_us == 0) {
                SCP_WARN(())("interval_us is 0; stopping timeprinter thread to avoid zero-time livelock");
                return;
            }

            const sc_core::sc_time::value_type rem_ticks = max_ticks - sc_core::sc_time_stamp().value();
            sc_core::sc_time::value_type period_ticks = 0;
            if (one_us > sc_core::SC_ZERO_TIME) {
                const sc_core::sc_time::value_type ticks_per_us = one_us.value();
                if (period_us > rem_ticks / ticks_per_us) {
                    SCP_WARN(())("interval_us ({}) exceeds remaining representable sc_time range; stopping timeprinter",
                                 period_us);
                    return;
                }
                period_ticks = period_us * ticks_per_us;
            } else {
                if (us_per_tick == 0) {
                    SCP_WARN(())("interval_us ({}) rounds to SC_ZERO_TIME under current time resolution; stopping timeprinter",
                                 period_us);
                    return;
                }
                period_ticks = (period_us / us_per_tick) + ((period_us % us_per_tick) >= (us_per_tick / 2) ? 1 : 0);
                if (period_ticks == 0) {
                    SCP_WARN(())("interval_us ({}) rounds to SC_ZERO_TIME under current time resolution; stopping timeprinter",
                                 period_us);
                    return;
                }
                if (period_ticks > rem_ticks) {
                    SCP_WARN(())("interval_us ({}) exceeds remaining representable sc_time range; stopping timeprinter",
                                 period_us);
                    return;
                }
            }

            const double elapsed_s = std::chrono::duration<double>(
                                         std::chrono::steady_clock::now() - startRT)
                                         .count();
            SCP_INFO(())("time stamp real time: {:.6}s", elapsed_s);
            sc_core::wait(sc_core::sc_time::from_value(period_ticks));
        }
    }
};

extern "C" void module_register();

#endif //  TIMEPRINTER_H