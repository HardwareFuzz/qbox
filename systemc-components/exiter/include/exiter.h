/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All Rights Reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef EXITER_H
#define EXITER_H

#include <systemc>
#include <scp/report.h>
#include <cci_configuration>
#include "tlm.h"
#include "tlm_utils/simple_target_socket.h"
#include <tlm_sockets_buswidth.h>
#include <cstring>
#include <module_factory_registery.h>

/**
 * @brief exiter: sc_module that when writen to, exits !
 */
SC_MODULE (exiter) {
    SCP_LOGGER();

protected:
    tlm_utils::simple_target_socket<exiter, DEFAULT_TLM_BUSWIDTH> socket;

public:
    void b_transport(tlm::tlm_generic_payload & trans, sc_core::sc_time & delay)
    {
        unsigned char* ptr = trans.get_data_ptr();
        const unsigned int len = trans.get_data_length();
        switch (trans.get_command()) {
        case tlm::TLM_READ_COMMAND: {
            if (len > 0 && ptr == nullptr) {
                trans.set_response_status(tlm::TLM_GENERIC_ERROR_RESPONSE);
                return;
            }
            if (len > 0) {
                std::memset(ptr, 0, len);
            }
            trans.set_response_status(tlm::TLM_OK_RESPONSE);
            break;
        }
        case tlm::TLM_WRITE_COMMAND: {
            if (len > 0 && ptr == nullptr) {
                trans.set_response_status(tlm::TLM_GENERIC_ERROR_RESPONSE);
                return;
            }
            uint64_t value = 0;
            const unsigned int copy_len = len > sizeof(value) ? sizeof(value) : len;
            if (copy_len > 0) {
                std::memcpy(&value, ptr, copy_len);
            }
            if (value) {
                auto previous_actions = sc_core::sc_report_handler::set_actions(sc_core::SC_ERROR,
                                                                                sc_core::SC_LOG | sc_core::SC_DISPLAY);
                SC_REPORT_ERROR("Exiter", ("Abnormal value: " + std::to_string(value)).c_str());
                sc_core::sc_report_handler::set_actions(sc_core::SC_ERROR, previous_actions);
            }
            trans.set_response_status(tlm::TLM_OK_RESPONSE);
            sc_core::sc_stop();
            break;
        }
        default:
            trans.set_response_status(tlm::TLM_COMMAND_ERROR_RESPONSE);
            SCP_ERR(()) << "TLM command not supported";
            break;
        }
    }

    SC_CTOR (exiter) : socket("target_socket")
        {
            socket.register_b_transport(this, &exiter::b_transport);
        }
};

extern "C" void module_register();

#endif //  EXITER_H
