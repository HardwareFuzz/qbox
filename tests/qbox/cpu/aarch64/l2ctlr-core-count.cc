/*
 * This file is part of libqbox
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <algorithm>
#include <vector>

#include "test/cpu.h"
#include "test/tester/mmio.h"

#include "cortex-a53.h"
#include "qemu-instance.h"

class CpuArmCortexA53L2CtlrCoreCountTest : public CpuArmTestBench<cpu_arm_cortexA53, CpuTesterMmio>
{
protected:
    std::vector<bool> m_seen;
    gs::async_event m_aev;

public:
    CpuArmCortexA53L2CtlrCoreCountTest(const sc_core::sc_module_name& n)
        : CpuArmTestBench<cpu_arm_cortexA53, CpuTesterMmio>(n), m_seen(p_num_cpu, false), m_aev("aev")
    {
        for (auto& cpu : m_cpus) {
            cpu.p_core_count = p_num_cpu;
        }
        m_aev.async_attach_suspending();
        load_firmware_binary(FIRMWARE_BIN_PATH, MEM_ADDR, { static_cast<uint64_t>(CpuTesterMmio::MMIO_ADDR) });
    }

    ~CpuArmCortexA53L2CtlrCoreCountTest() override = default;

    void mmio_write(int id, uint64_t addr, uint64_t data, size_t len) override
    {
        int cpuid = addr >> 3;
        uint64_t expected = static_cast<uint64_t>(std::min<int>(p_num_cpu - 1, 3));

        TEST_ASSERT(cpuid >= 0 && cpuid < p_num_cpu);
        TEST_ASSERT(!m_seen[cpuid]);
        TEST_ASSERT(data == expected);

        m_seen[cpuid] = true;
        for (int i = 0; i < p_num_cpu; i++) {
            if (!m_seen[i]) {
                return;
            }
        }
        m_aev.async_detach_suspending();
    }

    void end_of_simulation() override
    {
        CpuArmTestBench<cpu_arm_cortexA53, CpuTesterMmio>::end_of_simulation();

        for (int i = 0; i < p_num_cpu; i++) {
            TEST_ASSERT(m_seen[i]);
        }
    }
};

int sc_main(int argc, char* argv[]) { return run_testbench<CpuArmCortexA53L2CtlrCoreCountTest>(argc, argv); }
