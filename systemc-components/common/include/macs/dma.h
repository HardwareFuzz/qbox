/*
 * Copyright (c) 2022-2023 Qualcomm Innovation Center, Inc. All Rights Reserved.
 * Author: GreenSocs 2022
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#pragma once
#include <tlm_sockets_buswidth.h>
#include <module_factory_registery.h>

class dma : public sc_core::sc_module
{
public:
    tlm_utils::simple_initiator_socket<dma, DEFAULT_TLM_BUSWIDTH> socket;

    tlm::tlm_dmi dmi_data;
    bool dmi_valid;

    dma(const sc_core::sc_module_name& name): sc_core::sc_module(name), socket("socket")
    {
        dmi_valid = false;
        socket.register_invalidate_direct_mem_ptr(this, &dma::invalidate_direct_mem_ptr);
    }

    ~dma() {}

    void invalidate_direct_mem_ptr(sc_dt::uint64 start_range, sc_dt::uint64 end_range)
    {
        if (!dmi_valid) {
            return;
        }
        if (start_range <= dmi_data.get_end_address() && end_range >= dmi_data.get_start_address()) {
            dmi_valid = false;
        }
    }

    void bus_do(uint64_t addr, uint8_t* data, uint32_t size, bool is_write)
    {
        tlm::tlm_generic_payload trans;

        if (size == 0) {
            return;
        }

        if (dmi_valid && dmi_data.get_dmi_ptr() != nullptr &&
            dmi_data.get_end_address() >= dmi_data.get_start_address() &&
            addr >= dmi_data.get_start_address() &&
            addr <= dmi_data.get_end_address() &&
            static_cast<uint64_t>(size - 1) <= dmi_data.get_end_address() - addr) {
            if (is_write && dmi_data.is_write_allowed()) {
                uint64_t off = addr - dmi_data.get_start_address();
                unsigned char* ptr = dmi_data.get_dmi_ptr();
                memcpy(ptr + off, data, size);
                return;
            } else if (!is_write && dmi_data.is_read_allowed()) {
                uint64_t off = addr - dmi_data.get_start_address();
                unsigned char* ptr = dmi_data.get_dmi_ptr();
                memcpy(data, ptr + off, size);
                return;
            }
        }

        trans.set_command(is_write ? tlm::TLM_WRITE_COMMAND : tlm::TLM_READ_COMMAND);
        trans.set_address(addr);
        trans.set_data_ptr(reinterpret_cast<unsigned char*>(data));
        trans.set_data_length(size);
        trans.set_streaming_width(size);
        trans.set_byte_enable_length(0);
        trans.set_dmi_allowed(false);
        trans.set_response_status(tlm::TLM_INCOMPLETE_RESPONSE);

        sc_core::sc_time delay(sc_core::SC_ZERO_TIME);
        socket->b_transport(trans, delay);

        if (trans.is_response_ok() && trans.is_dmi_allowed()) {
            tlm::tlm_dmi new_dmi;
            if (socket->get_direct_mem_ptr(trans, new_dmi) && new_dmi.get_dmi_ptr() != nullptr &&
                new_dmi.get_end_address() >= new_dmi.get_start_address()) {
                dmi_data = new_dmi;
                dmi_valid = true;
            }
        }
    }

    void bus_write(uint64_t addr, uint8_t* data, uint32_t size) { bus_do(addr, data, size, 1); }

    void bus_read(uint64_t addr, uint8_t* data, uint32_t size) { bus_do(addr, data, size, 0); }
};
