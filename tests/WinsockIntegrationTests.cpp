#include <WinSock2.h>
#include <WS2tcpip.h>
#include <CppUnitTest.h>

#include <array>
#include <memory>
#include <thread>

#include "modubus/ModbusClient.hpp"
#include "modubus/PduCodec.hpp"
#include "modubus/adapters/TcpAdapter.hpp"
#include "modubus/transport/WinsockTransport.hpp"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace esk::modubus::tests
{
    namespace
    {
        void ThrRunLoopbackServer(SOCKET hListener)
        {
            const SOCKET H_ACCEPTED = accept(hListener, nullptr, nullptr);
            if (H_ACCEPTED == INVALID_SOCKET)
            {
                return;
            }

            std::array<uint8_t, 12> arrRequest{};
            size_t nOffset = 0;
            while (nOffset < arrRequest.size())
            {
                const int32_t N_RECEIVED =
                    recv(H_ACCEPTED, reinterpret_cast<char*>(arrRequest.data() + nOffset),
                         static_cast<int>(arrRequest.size() - nOffset), 0);
                if (N_RECEIVED <= 0)
                {
                    closesocket(H_ACCEPTED);
                    return;
                }
                nOffset += static_cast<size_t>(N_RECEIVED);
            }

            const std::array<uint8_t, 11> ARR_RESPONSE{
                arrRequest[0],
                arrRequest[1],
                0,
                0,
                0,
                5,
                arrRequest[6],
                0x03,
                0x02,
                0x12,
                0x34
            };
            size_t nSentOffset = 0;
            while (nSentOffset < ARR_RESPONSE.size())
            {
                const int32_t N_SENT =
                    send(H_ACCEPTED, reinterpret_cast<const char*>(ARR_RESPONSE.data() + nSentOffset),
                         static_cast<int>(ARR_RESPONSE.size() - nSentOffset), 0);
                if (N_SENT <= 0)
                {
                    break;
                }
                nSentOffset += static_cast<size_t>(N_SENT);
            }
            closesocket(H_ACCEPTED);
        }
    } // namespace

    TEST_CLASS(CWinsockIntegrationTests)
    {
    public:
        TEST_METHOD(ClientReadsRegisterThroughLoopbackWinsock)
        {
            WSADATA stData{};
            Assert::AreEqual(0, WSAStartup(MAKEWORD(2, 2), &stData));

            const SOCKET H_LISTENER = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            Assert::AreNotEqual(INVALID_SOCKET, H_LISTENER);

            sockaddr_in stAddress{};
            stAddress.sin_family = AF_INET;
            stAddress.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            stAddress.sin_port = 0;
            Assert::AreEqual(
                0,
                bind(H_LISTENER, reinterpret_cast<sockaddr*>(&stAddress), sizeof(stAddress)));
            Assert::AreEqual(0, listen(H_LISTENER, 1));

            int32_t nAddressLength = sizeof(stAddress);
            Assert::AreEqual(
                0,
                getsockname(H_LISTENER, reinterpret_cast<sockaddr*>(&stAddress), &nAddressLength));
            const uint16_t W_PORT = ntohs(stAddress.sin_port);

            std::thread serverThread(ThrRunLoopbackServer, H_LISTENER);

            std::unique_ptr<CWinsockTransport> pTcp =
                std::make_unique<CWinsockTransport>("127.0.0.1", W_PORT);
            std::unique_ptr<CTcpAdapter> pAdapter = std::make_unique<CTcpAdapter>(std::move(pTcp));
            CModbusClient client(std::move(pAdapter), 1);
            client.SetTimeouts({
                std::chrono::seconds{2},
                std::chrono::seconds{2},
                std::chrono::seconds{2}
            });

            CResult<void, CModbusError> cConnected = client.Connect();
            Assert::IsTrue(cConnected.HasValue());
            CResult<std::vector<uint16_t>, CModbusError> cRegisters =
                client.ReadHoldingRegisters(100, 1);
            Assert::IsTrue(cRegisters.HasValue());
            Assert::AreEqual<size_t>(1, cRegisters.GetValue().size());
            Assert::AreEqual<uint16_t>(0x1234, cRegisters.GetValue()[0]);

            client.Close();
            serverThread.join();
            closesocket(H_LISTENER);
            WSACleanup();
        }
    };

} // namespace modubus::tests
