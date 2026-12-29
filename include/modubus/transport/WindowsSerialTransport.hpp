/**
 * @file	    WindowsSerialTransport.hpp
 * @author	    yc.jeon (Eskeptor)
 * @version     1.0.0
 * @date        2026.12.29
 */

#pragma once

#ifndef NOMINMAX
    #define NOMINMAX
#endif
#include <Windows.h>
#include <cstdint>
#include <string>
#include <string_view>

#include "modubus/transport/ISerialTransport.hpp"

namespace esk::modubus
{
    enum class eParity : uint8_t
    {
        None,
        Odd,
        Even,
        Mark,
        Space
    };

    enum class eStopBits : uint8_t
    {
        One,
        OnePointFive,
        Two
    };

    struct SSerialOptions
    {
        std::string PortName{"COM1"};
        uint32_t BaudRate{9600};
        uint8_t ByteSize{8};
        eParity Parity{eParity::None};
        eStopBits StopBits{eStopBits::One};
    };

    class CWindowsSerialTransport final : public ISerialTransport
    {
    public:
        explicit CWindowsSerialTransport(SSerialOptions stOptions);
        ~CWindowsSerialTransport() override;

        CResult<void, CModbusError> Connect() override;
        void Close() noexcept override;
        bool IsConnected() const noexcept override;
        CResult<size_t, CModbusError> Write(
            std::span<const uint8_t> arrBytes,
            std::chrono::milliseconds timeout) override;
        CResult<size_t, CModbusError> Read(
            std::span<uint8_t> arrDestination,
            std::chrono::milliseconds timeout) override;

    private:
        static std::wstring GetPortPath(std::string_view strPortName);
        CResult<void, CModbusError> ApplyTimeouts(
            std::chrono::milliseconds readTimeout,
            std::chrono::milliseconds writeTimeout);

    private:
        SSerialOptions m_Options;
        HANDLE m_hHandle{INVALID_HANDLE_VALUE};
    };
} // namespace modubus
