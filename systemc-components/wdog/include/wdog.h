/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All Rights Reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#pragma once

#include <scp/report.h>
#include <tlm_utils/simple_target_socket.h>

#include <cstring>
#include <fstream>
#include <systemc>
#include <tlm>
#include <module_factory_registery.h>
#include <tlm_sockets_buswidth.h>

namespace gs {

template <unsigned int BUSWIDTH = DEFAULT_TLM_BUSWIDTH>
class wdog : public sc_core::sc_module
{
protected:
    uint32_t regs[0x1000]; // byte-indexed by addr; must span the full 0x1000 region
    void b_transport(tlm::tlm_generic_payload& txn, sc_core::sc_time& delay)
    {
        unsigned int len = txn.get_data_length();
        unsigned char* ptr = txn.get_data_ptr();
        sc_dt::uint64 addr = txn.get_address();

        if (txn.get_streaming_width() < len) {
            SCP_ERR(SCMOD) << "not supported.";
            txn.set_response_status(tlm::TLM_BURST_ERROR_RESPONSE);
            return;
        }
        if (ptr == nullptr || len == 0 || len > sizeof(uint32_t)) {
            txn.set_response_status(tlm::TLM_BURST_ERROR_RESPONSE);
            return;
        }
        if (addr >= (sizeof(regs) / sizeof(regs[0]))) {
            txn.set_response_status(tlm::TLM_ADDRESS_ERROR_RESPONSE);
            return;
        }

        switch (txn.get_command()) {
        case tlm::TLM_READ_COMMAND: {
            uint32_t val = regs[addr];
            std::memcpy(ptr, &val, len);
            break;
        }
        case tlm::TLM_WRITE_COMMAND: {
            uint32_t val = 0;
            std::memcpy(&val, ptr, len);
            regs[addr] = val;
            break;
        }
        default:
            break;
        }
        txn.set_response_status(tlm::TLM_OK_RESPONSE);

        txn.set_dmi_allowed(false);
    }

public:
    tlm_utils::simple_target_socket<wdog, BUSWIDTH> socket;

    wdog(sc_core::sc_module_name name): socket("socket")
    {
        socket.register_b_transport(this, &wdog::b_transport);
        memset(regs, 0, sizeof(regs));
        regs[0xc] = 0xdeadbeef;
    }
};
} // namespace gs
extern "C" void module_register();
