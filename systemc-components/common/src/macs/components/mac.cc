/*
 * Copyright (c) 2022-2023 Qualcomm Innovation Center, Inc. All Rights Reserved.
 * Author: GreenSocs 2022
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <cstdlib>
#include <iostream>
#include <sstream>
#include <vector>

#include <macs/mac.h>

uint32_t MACAddress::lo() const
{
    return ((uint32_t)m_bytes[0] << 0) | ((uint32_t)m_bytes[1] << 8) | ((uint32_t)m_bytes[2] << 16) |
           ((uint32_t)m_bytes[3] << 24);
}

uint16_t MACAddress::hi() const { return ((uint16_t)m_bytes[4] << 0) | ((uint16_t)m_bytes[5] << 8); }

void MACAddress::set_lo(uint32_t value)
{
    m_bytes[0] = (value >> 0) & 0xff;
    m_bytes[1] = (value >> 8) & 0xff;
    m_bytes[2] = (value >> 16) & 0xff;
    m_bytes[3] = (value >> 24) & 0xff;
}

void MACAddress::set_hi(uint16_t value)
{
    m_bytes[4] = (value >> 0) & 0xff;
    m_bytes[5] = (value >> 8) & 0xff;
}

void MACAddress::zero() { memset(m_bytes, 0, 6); }

bool MACAddress::set_from_str(const std::string& mac)
{
    if (mac.size() != 17) {
        return false;
    }

    uint8_t parsed[6];
    for (int i = 0; i < 6; i++) {
        size_t pos = static_cast<size_t>(i) * 3;
        if (i < 5 && mac[pos + 2] != ':') {
            return false;
        }
        std::string octet = mac.substr(pos, 2);
        if (octet.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) {
            return false;
        }
        parsed[i] = static_cast<uint8_t>(std::strtoul(octet.c_str(), nullptr, 16));
    }

    std::memcpy(m_bytes, parsed, sizeof(m_bytes));
    return true;
}
