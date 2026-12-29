/**
 * @file	    IModbusAdapter.hpp
 * @author	    yc.jeon (Eskeptor)
 * @version     1.0.0
 * @date        2026.12.29
 */

#pragma once

#include "modubus/ModbusTypes.hpp"

namespace esk::modubus
{
    class IModbusAdapter
    {
    public:
        virtual ~IModbusAdapter() = default;

        virtual CResult<void, CModbusError> Connect() = 0;
        virtual void Close() noexcept = 0;
        virtual bool IsConnected() const noexcept = 0;
        virtual void SetTimeouts(const STimeoutOptions& stTimeouts) = 0;
        virtual CResult<SPdu, CModbusError> Execute(uint8_t byUnitId, const SPdu& stRequest) = 0;
    };
} // namespace modubus
