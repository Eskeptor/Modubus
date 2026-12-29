/**
 * @file	    TcpAdapter.hpp
 * @author	    yc.jeon (Eskeptor)
 * @version     1.0.0
 * @date        2026.12.29
 */

#pragma once

#include <memory>

#include "modubus/adapters/IModbusAdapter.hpp"
#include "modubus/transport/ITcpTransport.hpp"

namespace esk::modubus
{
    class CTcpAdapter final : public IModbusAdapter
    {
    public:
        explicit CTcpAdapter(std::unique_ptr<ITcpTransport> pTransport);
        ~CTcpAdapter() override;

        CResult<void, CModbusError> Connect() override;
        void Close() noexcept override;
        bool IsConnected() const noexcept override;
        void SetTimeouts(const STimeoutOptions& stTimeouts) override;
        CResult<SPdu, CModbusError> Execute(uint8_t byUnitId, const SPdu& stRequest) override;

    private:
        CResult<std::vector<uint8_t>, CModbusError> ReadAdu();
        CResult<std::vector<uint8_t>, CModbusError> ReadExact(size_t nSize);

    private:
        std::unique_ptr<ITcpTransport> m_pTransport;
        STimeoutOptions m_Timeouts{};
        uint16_t m_NextTransactionId{0};
    };
} // namespace modubus
