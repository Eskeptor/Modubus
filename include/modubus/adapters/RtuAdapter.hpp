/**
 * @file	    RtuAdapter.hpp
 * @author	    yc.jeon (Eskeptor)
 * @version     1.0.0
 * @date        2026.12.29
 */

#pragma once

#include <memory>

#include "modubus/adapters/IModbusAdapter.hpp"
#include "modubus/transport/ISerialTransport.hpp"

namespace esk::modubus
{
    class CRtuAdapter final : public IModbusAdapter
    {
    public:
        explicit CRtuAdapter(std::unique_ptr<ISerialTransport> pTransport);
        ~CRtuAdapter() override;

        CResult<void, CModbusError> Connect() override;
        void Close() noexcept override;
        bool IsConnected() const noexcept override;
        void SetTimeouts(const STimeoutOptions& stTimeouts) override;
        CResult<SPdu, CModbusError> Execute(uint8_t byUnitId, const SPdu& stRequest) override;

        static uint16_t CalculateCrc16(std::span<const uint8_t> arrBytes) noexcept;

    private:
        CResult<SPdu, CModbusError> ReadResponse(uint8_t byExpectedUnitId, eFunctionCode eExpectedFunction);

    private:
        std::unique_ptr<ISerialTransport> m_pTransport;
        STimeoutOptions m_Timeouts{};
    };
} // namespace modubus
