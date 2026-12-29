/**
 * @file	    WinsockTransport.hpp
 * @author	    yc.jeon (Eskeptor)
 * @version     1.0.0
 * @date        2026.12.29
 */

#pragma once

#include <cstdint>
#include <string>
#include <span>

#include "modubus/transport/ITcpTransport.hpp"

namespace esk::modubus
{
    class CWinsockTransport final : public ITcpTransport
    {
    public:
        CWinsockTransport(std::string strHost, uint16_t wPort);
        ~CWinsockTransport() override;

        CResult<void, CModbusError> Connect(std::chrono::milliseconds timeout) override;
        void Close() noexcept override;
        bool IsConnected() const noexcept override;
        CResult<size_t, CModbusError> Write(
            std::span<const uint8_t> arrBytes,
            std::chrono::milliseconds timeout) override;
        CResult<size_t, CModbusError> Read(
            std::span<uint8_t> arrDestination,
            std::chrono::milliseconds timeout) override;

    private:
        CResult<void, CModbusError> WaitWritable(std::chrono::milliseconds timeout);

    private:
        std::string m_Host;
        uint16_t m_Port;
        std::uintptr_t m_SocketValue{~std::uintptr_t{0}};
        bool m_bConnected{false};
        bool m_bWinsockStarted{false};
    };
} // namespace modubus
