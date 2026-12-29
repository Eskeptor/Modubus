/**
 * @file	    ModbusError.hpp
 * @author	    yc.jeon (Eskeptor)
 * @version     1.0.0
 * @date        2026.12.29
 */

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace esk::modubus
{
    enum class eModbusErrorCategory : uint8_t
    {
        InvalidArgument,
        Connection,
        Transport,
        Timeout,
        InvalidCrc,
        InvalidFrame,
        Protocol,
        ModbusException,
        Unsupported
    };

    enum class eModbusExceptionCode : uint8_t
    {
        None = 0x00,
        IllegalFunction = 0x01,
        IllegalDataAddress = 0x02,
        IllegalDataValue = 0x03,
        ServerDeviceFailure = 0x04,
        Acknowledge = 0x05,
        ServerDeviceBusy = 0x06,
        NegativeAcknowledge = 0x07,
        MemoryParityError = 0x08,
        GatewayPathUnavailable = 0x0A,
        GatewayTargetFailedToRespond = 0x0B
    };

    class CModbusError
    {
    public:
        CModbusError(eModbusErrorCategory eCategory, std::string strMessage)
            : CModbusError(eCategory, std::move(strMessage)
            , eModbusExceptionCode::None, 0)
        {
        }

        CModbusError(
            eModbusErrorCategory eCategory,
            std::string strMessage, eModbusExceptionCode eExceptionCode,
            int64_t nSystemError)
            : m_Category(eCategory)
            , m_Message(std::move(strMessage))
            , m_ExceptionCode(eExceptionCode)
            , m_SystemError(nSystemError)
        {
        }

        static CModbusError CreateInvalidArgument(std::string strMessage)
        {
            return { eModbusErrorCategory::InvalidArgument, std::move(strMessage) };
        }

        static CModbusError CreateConnection(std::string strMessage, int64_t nSystemError = 0)
        {
            return { eModbusErrorCategory::Connection, std::move(strMessage), eModbusExceptionCode::None, nSystemError };
        }

        static CModbusError CreateTransport(std::string strMessage, int64_t nSystemError = 0)
        {
            return { eModbusErrorCategory::Transport, std::move(strMessage), eModbusExceptionCode::None, nSystemError };
        }

        static CModbusError CreateTimeout(std::string strMessage = "Operation timed out")
        {
            return { eModbusErrorCategory::Timeout, std::move(strMessage) };
        }

        static CModbusError CreateException(eModbusExceptionCode eExceptionCode)
        {
            return { eModbusErrorCategory::ModbusException, "Modbus exception response", eExceptionCode, 0 };
        }

        eModbusErrorCategory GetCategory() const noexcept
        {
            return m_Category;
        }

        std::string_view GetMessage() const noexcept
        {
            return m_Message;
        }

        eModbusExceptionCode GetExceptionCode() const noexcept
        {
            return m_ExceptionCode;
        }

        int64_t GetSystemError() const noexcept
        {
            return m_SystemError;
        }

    private:
        eModbusErrorCategory m_Category;
        std::string m_Message;
        eModbusExceptionCode m_ExceptionCode;
        int64_t m_SystemError;
    };

} // namespace modubus
