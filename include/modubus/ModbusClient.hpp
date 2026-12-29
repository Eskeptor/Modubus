/**
 * @file	    ModbusClient.hpp
 * @author	    yc.jeon (Eskeptor)
 * @version     1.0.0
 * @date        2026.12.29
 */

#pragma once

#include <memory>
#include <span>
#include <vector>

#include "modubus/adapters/IModbusAdapter.hpp"

namespace esk::modubus
{

    class CModbusClient
    {
    public:
        explicit CModbusClient(std::unique_ptr<IModbusAdapter> pAdapter, uint8_t byDefaultUnitId = 1);

        CResult<void, CModbusError> Connect();
        void Close() noexcept;
        bool IsConnected() const noexcept;
        void SetTimeouts(const STimeoutOptions& stTimeouts);
        void SetReadRetries(size_t nCount) noexcept;

        CResult<std::vector<bool>, CModbusError> ReadCoils(uint16_t wAddress, uint16_t wQuantity);
        CResult<std::vector<bool>, CModbusError> ReadDiscreteInputs(uint16_t wAddress, uint16_t wQuantity);
        CResult<std::vector<uint16_t>, CModbusError> ReadHoldingRegisters(uint16_t wAddress, uint16_t wQuantity);
        CResult<std::vector<uint16_t>, CModbusError> ReadInputRegisters(uint16_t wAddress, uint16_t wQuantity);
        CResult<void, CModbusError> WriteSingleCoil(uint16_t wAddress, bool bValue);
        CResult<void, CModbusError> WriteSingleRegister(uint16_t wAddress, uint16_t wValue);
        CResult<void, CModbusError> WriteMultipleCoils(uint16_t wAddress, std::span<const bool> arrValues);
        CResult<void, CModbusError> WriteMultipleRegisters(uint16_t wAddress, std::span<const uint16_t> arrValues);

        void SetDefaultUnitId(uint8_t byUnitId) noexcept;
        uint8_t GetDefaultUnitId() const noexcept;

    private:
        CResult<SPdu, CModbusError> ExecuteRead(eFunctionCode eFunction, uint16_t wAddress, uint16_t wQuantity);
        CResult<SPdu, CModbusError> ExecuteWrite(const SPdu& stRequest);

        static bool IsRetryable(const CModbusError& cError) noexcept;

    private:
        std::unique_ptr<IModbusAdapter> m_pAdapter;
        uint8_t m_DefaultUnitId;
        SRetryOptions m_RetryOptions{};
    };

} // namespace modubus
