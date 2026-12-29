#include <WinSock2.h>
#include <WS2tcpip.h>
#include <algorithm>
#include <limits>
#include <memory>
#include <string>

#include "modubus/transport/WinsockTransport.hpp"

#pragma comment(lib, "Ws2_32.lib")

namespace esk::modubus
{
    namespace
    {
        constexpr std::uintptr_t INVALID_SOCKET_VALUE = ~std::uintptr_t{0};

        SOCKET GetSocket(std::uintptr_t nValue) noexcept
        {
            return static_cast<SOCKET>(nValue);
        }

        int32_t GetTimeoutMilliseconds(std::chrono::milliseconds timeout)
        {
            const std::chrono::milliseconds::rep N_COUNT = timeout.count();
            if (N_COUNT <= 0)
            {
                return 1;
            }
            return static_cast<int32_t>(std::min<std::chrono::milliseconds::rep>(
                N_COUNT, static_cast<std::chrono::milliseconds::rep>((std::numeric_limits<int32_t>::max)())));
        }

        CModbusError CreateSocketError(std::string strOperation, int32_t nCode)
        {
            if (nCode == WSAETIMEDOUT)
            {
                return CModbusError::CreateTimeout();
            }
            return CModbusError::CreateTransport(std::move(strOperation) + " failed", static_cast<int64_t>(nCode));
        }

    } // namespace

    CWinsockTransport::CWinsockTransport(std::string strHost, uint16_t wPort)
        : m_Host(std::move(strHost))
        , m_Port(wPort)
    {

    }

    CWinsockTransport::~CWinsockTransport()
    {
        Close();
    }

    CResult<void, CModbusError> CWinsockTransport::Connect(std::chrono::milliseconds timeout)
    {
        Close();
        WSADATA stData{};
        if (const int32_t N_STARTUP = WSAStartup(MAKEWORD(2, 2), &stData); N_STARTUP != 0)
        {
            return CModbusError::CreateConnection("WSAStartup failed", N_STARTUP);
        }
        m_bWinsockStarted = true;

        addrinfo stHints{};
        stHints.ai_family = AF_UNSPEC;
        stHints.ai_socktype = SOCK_STREAM;
        stHints.ai_protocol = IPPROTO_TCP;
        addrinfo* pAddresses = nullptr;
        const std::string STR_PORT = std::to_string(m_Port);
        const int32_t N_RESOLVE_RESULT = getaddrinfo(m_Host.c_str(), STR_PORT.c_str(), &stHints, &pAddresses);
        if (N_RESOLVE_RESULT != 0)
        {
            WSACleanup();
            m_bWinsockStarted = false;
            return CModbusError::CreateConnection("Host resolution failed", N_RESOLVE_RESULT);
        }
        std::unique_ptr<addrinfo, decltype(&freeaddrinfo)> pAddressOwner(pAddresses, &freeaddrinfo);

        int32_t nLastError = 0;
        for (addrinfo* pAddress = pAddresses; pAddress != nullptr; pAddress = pAddress->ai_next)
        {
            const SOCKET H_SOCKET = ::socket(pAddress->ai_family, pAddress->ai_socktype, pAddress->ai_protocol);
            if (H_SOCKET == INVALID_SOCKET)
            {
                nLastError = WSAGetLastError();
                continue;
            }
            m_SocketValue = static_cast<std::uintptr_t>(H_SOCKET);
            u_long dwNonBlocking = 1;
            if (ioctlsocket(H_SOCKET, FIONBIO, &dwNonBlocking) == SOCKET_ERROR)
            {
                nLastError = WSAGetLastError();
                closesocket(H_SOCKET);
                m_SocketValue = INVALID_SOCKET_VALUE;
                continue;
            }
            if (::connect(H_SOCKET, pAddress->ai_addr, static_cast<int>(pAddress->ai_addrlen)) == SOCKET_ERROR)
            {
                const int32_t N_CONNECT_ERROR = WSAGetLastError();
                if (N_CONNECT_ERROR != WSAEWOULDBLOCK && N_CONNECT_ERROR != WSAEINPROGRESS)
                {
                    nLastError = N_CONNECT_ERROR;
                    closesocket(H_SOCKET);
                    m_SocketValue = INVALID_SOCKET_VALUE;
                    continue;
                }
                CResult<void, CModbusError> cWaitResult = WaitWritable(timeout);
                if (!cWaitResult)
                {
                    nLastError = static_cast<int32_t>(cWaitResult.GetError().GetSystemError());
                    closesocket(H_SOCKET);
                    m_SocketValue = INVALID_SOCKET_VALUE;
                    continue;
                }
            }
            dwNonBlocking = 0;
            if (ioctlsocket(H_SOCKET, FIONBIO, &dwNonBlocking) == SOCKET_ERROR)
            {
                nLastError = WSAGetLastError();
                closesocket(H_SOCKET);
                m_SocketValue = INVALID_SOCKET_VALUE;
                continue;
            }
            m_bConnected = true;
            return CResult<void, CModbusError>::Success();
        }

        WSACleanup();
        m_bWinsockStarted = false;
        return CModbusError::CreateConnection("Unable to connect to Modbus TCP endpoint", nLastError);
    }

    void CWinsockTransport::Close() noexcept
    {
        m_bConnected = false;
        if (m_SocketValue != INVALID_SOCKET_VALUE)
        {
            closesocket(GetSocket(m_SocketValue));
            m_SocketValue = INVALID_SOCKET_VALUE;
        }
        if (m_bWinsockStarted)
        {
            WSACleanup();
            m_bWinsockStarted = false;
        }
    }

    bool CWinsockTransport::IsConnected() const noexcept
    {
        return m_bConnected && m_SocketValue != INVALID_SOCKET_VALUE;
    }

    CResult<size_t, CModbusError> CWinsockTransport::Write(
        std::span<const uint8_t> arrBytes,
        std::chrono::milliseconds timeout)
    {
        if (!IsConnected())
        {
            return CModbusError::CreateConnection("TCP socket is not connected");
        }
        const int32_t N_TIMEOUT_MILLISECONDS = GetTimeoutMilliseconds(timeout);
        if (setsockopt(GetSocket(m_SocketValue), SOL_SOCKET, SO_SNDTIMEO,
                       reinterpret_cast<const char*>(&N_TIMEOUT_MILLISECONDS),
                       sizeof(N_TIMEOUT_MILLISECONDS)) == SOCKET_ERROR)
        {
            return CreateSocketError("Configuring TCP write timeout", WSAGetLastError());
        }
        if (arrBytes.size() > static_cast<size_t>((std::numeric_limits<int>::max)()))
        {
            return CModbusError::CreateInvalidArgument("TCP write buffer is too large");
        }
        const int32_t N_SENT = ::send(
            GetSocket(m_SocketValue),
            reinterpret_cast<const char*>(arrBytes.data()),
            static_cast<int>(arrBytes.size()),
            0);
        if (N_SENT == SOCKET_ERROR)
        {
            return CreateSocketError("Writing TCP socket", WSAGetLastError());
        }
        return static_cast<size_t>(N_SENT);
    }

    CResult<size_t, CModbusError> CWinsockTransport::Read(
        std::span<uint8_t> arrDestination,
        std::chrono::milliseconds timeout)
    {
        if (!IsConnected())
        {
            return CModbusError::CreateConnection("TCP socket is not connected");
        }
        const int32_t N_TIMEOUT_MILLISECONDS = GetTimeoutMilliseconds(timeout);
        if (setsockopt(GetSocket(m_SocketValue), SOL_SOCKET, SO_RCVTIMEO,
                       reinterpret_cast<const char*>(&N_TIMEOUT_MILLISECONDS),
                       sizeof(N_TIMEOUT_MILLISECONDS)) == SOCKET_ERROR)
        {
            return CreateSocketError("Configuring TCP read timeout", WSAGetLastError());
        }
        if (arrDestination.size() > static_cast<size_t>((std::numeric_limits<int>::max)()))
        {
            return CModbusError::CreateInvalidArgument("TCP read buffer is too large");
        }
        const int32_t N_RECEIVED = recv(
            GetSocket(m_SocketValue),
            reinterpret_cast<char*>(arrDestination.data()),
            static_cast<int>(arrDestination.size()),
            0);
        if (N_RECEIVED == SOCKET_ERROR)
        {
            return CreateSocketError("Reading TCP socket", WSAGetLastError());
        }
        if (N_RECEIVED == 0)
        {
            return CModbusError::CreateConnection("Remote endpoint closed the connection");
        }
        return static_cast<size_t>(N_RECEIVED);
    }

    CResult<void, CModbusError> CWinsockTransport::WaitWritable(std::chrono::milliseconds timeout)
    {
        fd_set stWritable{};
        FD_SET(GetSocket(m_SocketValue), &stWritable);
        fd_set stErrors = stWritable;
        timeval stWait{};
        stWait.tv_sec = static_cast<long>(timeout.count() / 1000);
        stWait.tv_usec = static_cast<long>((timeout.count() % 1000) * 1000);
        const int32_t N_READY = select(0, nullptr, &stWritable, &stErrors, &stWait);
        if (N_READY == 0)
        {
            return CModbusError::CreateTimeout("TCP connect timed out");
        }
        if (N_READY == SOCKET_ERROR)
        {
            return CModbusError::CreateConnection("Waiting for TCP connect failed", WSAGetLastError());
        }

        int32_t nConnectError = 0;
        int32_t nErrorLength = sizeof(nConnectError);
        if (getsockopt(GetSocket(m_SocketValue), SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&nConnectError),
                       &nErrorLength) == SOCKET_ERROR)
        {
            return CModbusError::CreateConnection("Reading TCP connect status failed", WSAGetLastError());
        }
        if (nConnectError != 0)
        {
            return CModbusError::CreateConnection("TCP connect failed", nConnectError);
        }
        return CResult<void, CModbusError>::Success();
    }

} // namespace modubus
