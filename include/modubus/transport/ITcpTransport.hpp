/**
 * @file	    ITcpTransport.hpp
 * @author	    yc.jeon (Eskeptor)
 * @version     1.0.0
 * @date        2026.12.29
 */

#pragma once

#include <cstddef>
#include <span>

#include "modubus/ModbusTypes.hpp"

namespace esk::modubus
{
    class ITcpTransport
    {
    public:
        virtual ~ITcpTransport() = default;

        virtual CResult<void, CModbusError> Connect(std::chrono::milliseconds timeout) = 0;
        virtual void Close() noexcept = 0;
        virtual bool IsConnected() const noexcept = 0;
        virtual CResult<size_t, CModbusError> Write(
            std::span<const uint8_t> arrBytes,
            std::chrono::milliseconds timeout) = 0;
        virtual CResult<size_t, CModbusError> Read(
            std::span<uint8_t> arrDestination,
            std::chrono::milliseconds timeout) = 0;
    };
} // namespace modubus
