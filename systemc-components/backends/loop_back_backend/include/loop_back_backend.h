/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All Rights Reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

/**
 * @file loop_back_backend.h
 * @brief loop_back_backend for biflow socket
 */

#ifndef _GS_LOOP_BACK_BACKEND_H_
#define _GS_LOOP_BACK_BACKEND_H_

#include <systemc>
#include <tlm.h>
#include <tlm_utils/simple_target_socket.h>
#include <uutils.h>
#include <ports/biflow-socket.h>
#include <module_factory_registery.h>

#include <scp/report.h>
class loop_back_backend : public sc_core::sc_module
{
    SCP_LOGGER();

public:
    gs::biflow_socket<loop_back_backend> socket;

    /**
     * loop_back_backend() - Construct the loop_back_backend
     * @name: this backend's name
     */
    loop_back_backend(sc_core::sc_module_name name): sc_core::sc_module(name), socket("biflow_socket")
    {
        SCP_TRACE(()) << "constructor";
        socket.register_b_transport(this, &loop_back_backend::b_transport);
    }

    void end_of_elaboration() { socket.can_receive_any(); }

    void b_transport(tlm::tlm_generic_payload& txn, sc_core::sc_time& t)
    {
        if (txn.get_command() != tlm::TLM_WRITE_COMMAND) {
            txn.set_response_status(tlm::TLM_COMMAND_ERROR_RESPONSE);
            return;
        }
        const unsigned int len = txn.get_data_length();
        uint8_t* data = txn.get_data_ptr();
        if (len > 0 && data == nullptr) {
            txn.set_response_status(tlm::TLM_GENERIC_ERROR_RESPONSE);
            return;
        }
        const unsigned int width = txn.get_streaming_width();
        const unsigned int n = (width > 0 && width < len) ? width : len;
        for (unsigned int i = 0; i < n; i++) {
            socket.enqueue(static_cast<unsigned char>(data[i]));
            SCP_DEBUG(())("loop_back_backend: sending {}", static_cast<char>(data[i]));
        }
        txn.set_response_status(tlm::TLM_OK_RESPONSE);
    }

    ~loop_back_backend() {}
};
extern "C" void module_register();
#endif
