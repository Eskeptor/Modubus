#include <algorithm>
#include <limits>

#include "modubus/transport/WindowsSerialTransport.hpp"

namespace esk::modubus
{
    namespace
    {
        DWORD ToDword(std::chrono::milliseconds timeout)
        {
            const std::chrono::milliseconds::rep N_COUNT = timeout.count();
            if (N_COUNT <= 0)
            {
                return 1U;
            }
            return static_cast<DWORD>(std::min<std::chrono::milliseconds::rep>(
                N_COUNT, static_cast<std::chrono::milliseconds::rep>((std::numeric_limits<DWORD>::max)())));
        }

        CModbusError CreateWindowsError(std::string_view strOperation, DWORD dwCode)
        {
            std::string strMessage(strOperation);
            strMessage += " failed";
            return CModbusError::CreateTransport(std::move(strMessage), static_cast<int64_t>(dwCode));
        }
    } // namespace

    CWindowsSerialTransport::CWindowsSerialTransport(SSerialOptions stOptions)
        : m_Options(std::move(stOptions))
    {

    }

    CWindowsSerialTransport::~CWindowsSerialTransport()
    {
        Close();
    }

    CResult<void, CModbusError> CWindowsSerialTransport::Connect()
    {
        Close();
        const std::wstring STR_PATH = GetPortPath(m_Options.PortName);
        const HANDLE H_HANDLE = CreateFileW(STR_PATH.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                                            FILE_ATTRIBUTE_NORMAL, nullptr);
        if (H_HANDLE == INVALID_HANDLE_VALUE)
        {
            return CreateWindowsError("Opening serial port", GetLastError());
        }
        m_hHandle = H_HANDLE;

        DCB stConfiguration{};
        stConfiguration.DCBlength = sizeof(stConfiguration);
        if (!GetCommState(m_hHandle, &stConfiguration))
        {
            const CModbusError C_ERROR = CreateWindowsError("Reading serial port state", GetLastError());
            Close();
            return C_ERROR;
        }
        stConfiguration.BaudRate = m_Options.BaudRate;
        stConfiguration.ByteSize = m_Options.ByteSize;
        stConfiguration.fParity = m_Options.Parity == eParity::None ? FALSE : TRUE;
        switch (m_Options.Parity)
        {
            case eParity::Odd:
                stConfiguration.Parity = ODDPARITY;
                break;
            case eParity::Even:
                stConfiguration.Parity = EVENPARITY;
                break;
            case eParity::Mark:
                stConfiguration.Parity = MARKPARITY;
                break;
            case eParity::Space:
                stConfiguration.Parity = SPACEPARITY;
                break;
            case eParity::None:
                stConfiguration.Parity = NOPARITY;
                break;
            default:
                break;
        }
        switch (m_Options.StopBits)
        {
            case eStopBits::One:
                stConfiguration.StopBits = ONESTOPBIT;
                break;
            case eStopBits::OnePointFive:
                stConfiguration.StopBits = ONE5STOPBITS;
                break;
            case eStopBits::Two:
                stConfiguration.StopBits = TWOSTOPBITS;
                break;
            default:
                break;
        }
        stConfiguration.fDtrControl = DTR_CONTROL_ENABLE;
        stConfiguration.fRtsControl = RTS_CONTROL_ENABLE;
        if (!SetCommState(m_hHandle, &stConfiguration))
        {
            const CModbusError C_ERROR = CreateWindowsError("Configuring serial port", GetLastError());
            Close();
            return C_ERROR;
        }
        if (!PurgeComm(m_hHandle, PURGE_RXCLEAR | PURGE_TXCLEAR))
        {
            const CModbusError C_ERROR = CreateWindowsError("Clearing serial buffers", GetLastError());
            Close();
            return C_ERROR;
        }
        return CResult<void, CModbusError>::Success();
    }

    void CWindowsSerialTransport::Close() noexcept
    {
        if (m_hHandle != INVALID_HANDLE_VALUE)
        {
            CloseHandle(m_hHandle);
            m_hHandle = INVALID_HANDLE_VALUE;
        }
    }

    bool CWindowsSerialTransport::IsConnected() const noexcept
    {
        return m_hHandle != INVALID_HANDLE_VALUE;
    }

    CResult<size_t, CModbusError> CWindowsSerialTransport::Write(
        std::span<const uint8_t> arrBytes,
        std::chrono::milliseconds timeout)
    {
        if (!IsConnected())
        {
            return CModbusError::CreateConnection("Serial port is not connected");
        }
        CResult<void, CModbusError> cTimeoutResult = ApplyTimeouts(std::chrono::milliseconds::max(), timeout);
        if (!cTimeoutResult)
        {
            return cTimeoutResult.GetError();
        }
        if (arrBytes.size() > static_cast<size_t>((std::numeric_limits<DWORD>::max)()))
        {
            return CModbusError::CreateInvalidArgument("Serial write buffer is too large");
        }
        DWORD dwWritten = 0;
        if (!WriteFile(m_hHandle, arrBytes.data(), static_cast<DWORD>(arrBytes.size()), &dwWritten, nullptr))
        {
            return CreateWindowsError("Writing serial port", GetLastError());
        }
        return static_cast<size_t>(dwWritten);
    }

    CResult<size_t, CModbusError> CWindowsSerialTransport::Read(
        std::span<uint8_t> arrDestination,
        std::chrono::milliseconds timeout)
    {
        if (!IsConnected())
        {
            return CModbusError::CreateConnection("Serial port is not connected");
        }
        CResult<void, CModbusError> cTimeoutResult = ApplyTimeouts(timeout, std::chrono::milliseconds::max());
        if (!cTimeoutResult)
        {
            return cTimeoutResult.GetError();
        }
        if (arrDestination.size() > static_cast<size_t>((std::numeric_limits<DWORD>::max)()))
        {
            return CModbusError::CreateInvalidArgument("Serial read buffer is too large");
        }
        DWORD dwRead = 0;
        if (!ReadFile(m_hHandle, arrDestination.data(), static_cast<DWORD>(arrDestination.size()), &dwRead, nullptr))
        {
            return CreateWindowsError("Reading serial port", GetLastError());
        }
        if (dwRead == 0U)
        {
            return CModbusError::CreateTimeout();
        }
        return static_cast<size_t>(dwRead);
    }

    std::wstring CWindowsSerialTransport::GetPortPath(std::string_view strPortName)
    {
        const bool B_ALREADY_EXTENDED = strPortName.starts_with("\\\\.");
        std::string strPrefix;
        if (!B_ALREADY_EXTENDED)
        {
            strPrefix = "\\\\.\\";
        }
        strPrefix.append(strPortName);
        return std::wstring(strPrefix.begin(), strPrefix.end());
    }

    CResult<void, CModbusError> CWindowsSerialTransport::ApplyTimeouts(
        std::chrono::milliseconds readTimeout,
        std::chrono::milliseconds writeTimeout)
    {
        COMMTIMEOUTS stTimeouts{};
        if (!GetCommTimeouts(m_hHandle, &stTimeouts))
        {
            return CreateWindowsError("Reading serial timeouts", GetLastError());
        }
        if (readTimeout != std::chrono::milliseconds::max())
        {
            stTimeouts.ReadIntervalTimeout = ToDword(readTimeout);
            stTimeouts.ReadTotalTimeoutMultiplier = 0;
            stTimeouts.ReadTotalTimeoutConstant = ToDword(readTimeout);
        }
        if (writeTimeout != std::chrono::milliseconds::max())
        {
            stTimeouts.WriteTotalTimeoutMultiplier = 0;
            stTimeouts.WriteTotalTimeoutConstant = ToDword(writeTimeout);
        }
        if (!SetCommTimeouts(m_hHandle, &stTimeouts))
        {
            return CreateWindowsError("Configuring serial timeouts", GetLastError());
        }
        return CResult<void, CModbusError>::Success();
    }
} // namespace modubus
