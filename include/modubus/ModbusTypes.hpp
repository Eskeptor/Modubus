/**
 * @file	    ModbusTypes.hpp
 * @author	    yc.jeon (Eskeptor)
 * @version     1.0.0
 * @date        2026.12.29
 */

#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "modubus/ModbusError.hpp"
#include "modubus/Result.hpp"

namespace esk::modubus
{
    enum class eFunctionCode : uint8_t
    {
        ReadCoils = 0x01,
        ReadDiscreteInputs = 0x02,
        ReadHoldingRegisters = 0x03,
        ReadInputRegisters = 0x04,
        WriteSingleCoil = 0x05,
        WriteSingleRegister = 0x06,
        WriteMultipleCoils = 0x0F,
        WriteMultipleRegisters = 0x10
    };

    struct SPdu
    {
        eFunctionCode Function;
        std::vector<uint8_t> Data;
    };

    struct STimeoutOptions
    {
        std::chrono::milliseconds Connect{3000};
        std::chrono::milliseconds Write{1000};
        std::chrono::milliseconds Read{1000};
    };

    struct SRetryOptions
    {
        size_t ReadRetries{0};
    };

    inline constexpr uint8_t GetByte(eFunctionCode eFunction) noexcept
    {
        return static_cast<uint8_t>(eFunction);
    }

} // namespace modubus
