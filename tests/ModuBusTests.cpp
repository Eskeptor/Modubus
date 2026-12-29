#include <CppUnitTest.h>

#include <algorithm>
#include <deque>
#include <memory>
#include <span>
#include <utility>
#include <variant>
#include <vector>

#include "modubus/ModbusClient.hpp"
#include "modubus/PduCodec.hpp"
#include "modubus/adapters/RtuAdapter.hpp"
#include "modubus/adapters/TcpAdapter.hpp"
#include "modubus/transport/ISerialTransport.hpp"
#include "modubus/transport/ITcpTransport.hpp"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace esk::modubus::tests
{
    namespace
    {
        class CScriptedSerialTransport final : public ISerialTransport
        {
        public:
            CResult<void, CModbusError> Connect() override
            {
                m_bConnected = true;
                return CResult<void, CModbusError>::Success();
            }

            void Close() noexcept override
            {
                m_bConnected = false;
            }

            bool IsConnected() const noexcept override
            {
                return m_bConnected;
            }

            CResult<size_t, CModbusError> Write(
                std::span<const uint8_t> arrBytes,
                std::chrono::milliseconds) override
            {
                m_arrWrites.insert(m_arrWrites.end(), arrBytes.begin(), arrBytes.end());
                return arrBytes.size();
            }

            CResult<size_t, CModbusError> Read(
                std::span<uint8_t> arrDestination,
                std::chrono::milliseconds) override
            {
                if (m_Reads.empty())
                {
                    return CModbusError::CreateTimeout();
                }
                arrDestination[0] = m_Reads.front();
                m_Reads.pop_front();
                return size_t{1};
            }

            void SetReads(std::span<const uint8_t> arrBytes)
            {
                m_Reads.assign(arrBytes.begin(), arrBytes.end());
            }

            bool IsReadEmpty() const noexcept
            {
                return m_Reads.empty();
            }

            const std::vector<uint8_t>& GetWrites() const noexcept
            {
                return m_arrWrites;
            }

        private:
            bool m_bConnected{true};
            std::vector<uint8_t> m_arrWrites;
            std::deque<uint8_t> m_Reads;
        };

        class CScriptedTcpTransport final : public ITcpTransport
        {
        public:
            CResult<void, CModbusError> Connect(std::chrono::milliseconds) override
            {
                m_bConnected = true;
                return CResult<void, CModbusError>::Success();
            }

            void Close() noexcept override
            {
                m_bConnected = false;
            }

            bool IsConnected() const noexcept override
            {
                return m_bConnected;
            }

            CResult<size_t, CModbusError> Write(
                std::span<const uint8_t> arrBytes,
                std::chrono::milliseconds) override
            {
                m_arrWrites.insert(m_arrWrites.end(), arrBytes.begin(), arrBytes.end());
                return arrBytes.size();
            }

            CResult<size_t, CModbusError> Read(
                std::span<uint8_t> arrDestination,
                std::chrono::milliseconds) override
            {
                if (m_Reads.empty())
                {
                    return CModbusError::CreateTimeout();
                }
                const size_t N_COUNT = std::min(arrDestination.size(), m_MaxRead);
                for (size_t nIndex = 0; nIndex < N_COUNT; ++nIndex)
                {
                    arrDestination[nIndex] = m_Reads.front();
                    m_Reads.pop_front();
                }
                return N_COUNT;
            }

            void SetReads(std::span<const uint8_t> arrBytes)
            {
                m_Reads.assign(arrBytes.begin(), arrBytes.end());
            }

            void AppendReads(std::span<const uint8_t> arrBytes)
            {
                m_Reads.insert(m_Reads.end(), arrBytes.begin(), arrBytes.end());
            }

            void SetMaxRead(size_t nMaxRead) noexcept
            {
                m_MaxRead = nMaxRead;
            }

            const std::vector<uint8_t>& GetWrites() const noexcept
            {
                return m_arrWrites;
            }

        private:
            bool m_bConnected{true};
            size_t m_MaxRead{1};
            std::vector<uint8_t> m_arrWrites;
            std::deque<uint8_t> m_Reads;
        };

        class CScriptedAdapter final : public IModbusAdapter
        {
        public:
            using Script = std::variant<SPdu, CModbusError>;

            CResult<void, CModbusError> Connect() override
            {
                m_bConnected = true;
                return CResult<void, CModbusError>::Success();
            }

            void Close() noexcept override
            {
                m_bConnected = false;
            }

            bool IsConnected() const noexcept override
            {
                return m_bConnected;
            }

            void SetTimeouts(const STimeoutOptions&) override
            {
            }

            CResult<SPdu, CModbusError> Execute(uint8_t, const SPdu&) override
            {
                ++m_ExecuteCount;
                if (m_Scripts.empty())
                {
                    return CModbusError::CreateTimeout();
                }

                const Script SCRIPT = std::move(m_Scripts.front());
                m_Scripts.pop_front();
                if (const CModbusError* P_ERROR = std::get_if<CModbusError>(&SCRIPT))
                {
                    return *P_ERROR;
                }
                return std::get<SPdu>(SCRIPT);
            }

            void AddScript(Script script)
            {
                m_Scripts.push_back(std::move(script));
            }

            size_t GetExecuteCount() const noexcept
            {
                return m_ExecuteCount;
            }

        private:
            bool m_bConnected{true};
            size_t m_ExecuteCount{0};
            std::deque<Script> m_Scripts;
        };

        std::vector<uint8_t> MakeRtuResponse(
            uint8_t byUnitId,
            std::span<const uint8_t> arrPdu)
        {
            std::vector<uint8_t> arrFrame;
            arrFrame.reserve(arrPdu.size() + 3U);
            arrFrame.push_back(byUnitId);
            arrFrame.insert(arrFrame.end(), arrPdu.begin(), arrPdu.end());
            const uint16_t W_CRC = CRtuAdapter::CalculateCrc16(arrFrame);
            arrFrame.push_back(static_cast<uint8_t>(W_CRC & 0xFFU));
            arrFrame.push_back(static_cast<uint8_t>(W_CRC >> 8U));
            return arrFrame;
        }

        std::vector<uint8_t> MakeTcpResponse(
            uint16_t wTransactionId,
            uint8_t byUnitId,
            std::span<const uint8_t> arrPdu)
        {
            const uint16_t W_LENGTH = static_cast<uint16_t>(arrPdu.size() + 1U);
            std::vector<uint8_t> arrFrame{
                static_cast<uint8_t>(wTransactionId >> 8U),
                static_cast<uint8_t>(wTransactionId),
                0,
                0,
                static_cast<uint8_t>(W_LENGTH >> 8U),
                static_cast<uint8_t>(W_LENGTH),
                byUnitId
            };
            arrFrame.reserve(arrFrame.size() + arrPdu.size());
            arrFrame.insert(arrFrame.end(), arrPdu.begin(), arrPdu.end());
            return arrFrame;
        }

    } // namespace

    TEST_CLASS(CPduCodecTests)
    {
    public:
        TEST_METHOD(KnownCrcVector)
        {
            const std::vector<uint8_t> ARR_DATA{0x01, 0x03, 0x00, 0x00, 0x00, 0x0A};
            Assert::AreEqual<uint16_t>(0xCDC5, CRtuAdapter::CalculateCrc16(ARR_DATA));
        }

        TEST_METHOD(ReadRequestUsesBigEndianAndRangeValidation)
        {
            CResult<SPdu, CModbusError> cRequest =
                pdu::MakeReadRequest(eFunctionCode::ReadHoldingRegisters, 0x1234, 10);
            Assert::IsTrue(cRequest.HasValue());
            Assert::AreEqual(
                static_cast<uint8_t>(eFunctionCode::ReadHoldingRegisters),
                static_cast<uint8_t>(cRequest.GetValue().Function));
            const std::vector<uint8_t> ARR_EXPECTED{0x12, 0x34, 0x00, 0x0A};
            Assert::IsTrue(ARR_EXPECTED == cRequest.GetValue().Data);

            CResult<SPdu, CModbusError> cInvalid =
                pdu::MakeReadRequest(eFunctionCode::ReadHoldingRegisters, 65535, 2);
            Assert::IsFalse(cInvalid.HasValue());
            Assert::AreEqual(
                static_cast<int32_t>(eModbusErrorCategory::InvalidArgument),
                static_cast<int32_t>(cInvalid.GetError().GetCategory()));
        }

        TEST_METHOD(CoilPackingAndBitDecoding)
        {
            const bool ARR_VALUES[] = {true, false, true, true, false, false, false, true, true, false};
            CResult<SPdu, CModbusError> cRequest = pdu::MakeWriteMultipleCoilsRequest(16, ARR_VALUES);
            Assert::IsTrue(cRequest.HasValue());
            const std::vector<uint8_t> ARR_EXPECTED{0x00, 0x10, 0x00, 0x0A, 0x02, 0x8D, 0x01};
            Assert::IsTrue(ARR_EXPECTED == cRequest.GetValue().Data);

            const SPdu ST_RESPONSE{eFunctionCode::ReadCoils, {2, 0x8D, 0x01}};
            CResult<std::vector<bool>, CModbusError> cDecoded = pdu::DecodeBits(ST_RESPONSE, 10);
            Assert::IsTrue(cDecoded.HasValue());
            Assert::AreEqual(size_t{10}, cDecoded.GetValue().size());
            Assert::IsTrue(cDecoded.GetValue()[0]);
            Assert::IsFalse(cDecoded.GetValue()[1]);
            Assert::IsFalse(cDecoded.GetValue()[9]);
        }

        TEST_METHOD(ExceptionResponseReturnsTypedError)
        {
            const std::vector<uint8_t> ARR_ENCODED{0x83, 0x02};
            CResult<SPdu, CModbusError> cDecoded = pdu::Decode(ARR_ENCODED);
            Assert::IsFalse(cDecoded.HasValue());
            Assert::AreEqual(
                static_cast<int32_t>(eModbusErrorCategory::ModbusException),
                static_cast<int32_t>(cDecoded.GetError().GetCategory()));
            Assert::AreEqual(
                static_cast<int32_t>(eModbusExceptionCode::IllegalDataAddress),
                static_cast<int32_t>(cDecoded.GetError().GetExceptionCode()));
        }

        TEST_METHOD(MalformedRegisterByteCountIsRejected)
        {
            const SPdu ST_RESPONSE{eFunctionCode::ReadHoldingRegisters, {2, 0x12}};
            CResult<std::vector<uint16_t>, CModbusError> cDecoded =
                pdu::DecodeRegisters(ST_RESPONSE, 2);
            Assert::IsFalse(cDecoded.HasValue());
            Assert::AreEqual(
                static_cast<int32_t>(eModbusErrorCategory::Protocol),
                static_cast<int32_t>(cDecoded.GetError().GetCategory()));
        }
    };

    TEST_CLASS(CAdapterTests)
    {
    public:
        TEST_METHOD(RtuAdapterEncodesRequestAndDecodesResponse)
        {
            std::unique_ptr<CScriptedSerialTransport> pTransport =
                std::make_unique<CScriptedSerialTransport>();
            CScriptedSerialTransport* pRawTransport = pTransport.get();
            const std::vector<uint8_t> ARR_RESPONSE_PDU{0x03, 0x02, 0x12, 0x34};
            const std::vector<uint8_t> ARR_RESPONSE = MakeRtuResponse(1, ARR_RESPONSE_PDU);
            pRawTransport->SetReads(ARR_RESPONSE);
            CRtuAdapter adapter(std::move(pTransport));

            CResult<SPdu, CModbusError> cRequest =
                pdu::MakeReadRequest(eFunctionCode::ReadHoldingRegisters, 0, 1);
            CResult<SPdu, CModbusError> cResult = adapter.Execute(1, cRequest.GetValue());
            Assert::IsTrue(cResult.HasValue());
            Assert::AreEqual(static_cast<uint8_t>(0x12), cResult.GetValue().Data[1]);
            Assert::AreEqual(static_cast<uint8_t>(0x34), cResult.GetValue().Data[2]);
            Assert::AreEqual<size_t>(8, pRawTransport->GetWrites().size());
        }

        TEST_METHOD(RtuAdapterRejectsInvalidCrc)
        {
            std::unique_ptr<CScriptedSerialTransport> pTransport =
                std::make_unique<CScriptedSerialTransport>();
            CScriptedSerialTransport* pRawTransport = pTransport.get();
            std::vector<uint8_t> arrResponse = MakeRtuResponse(1, std::vector<uint8_t>{0x03, 0x02, 0x12, 0x34});
            arrResponse.back() ^= 0x01;
            pRawTransport->SetReads(arrResponse);
            CRtuAdapter adapter(std::move(pTransport));
            CResult<SPdu, CModbusError> cRequest =
                pdu::MakeReadRequest(eFunctionCode::ReadHoldingRegisters, 0, 1);

            CResult<SPdu, CModbusError> cResult = adapter.Execute(1, cRequest.GetValue());
            Assert::IsFalse(cResult.HasValue());
            Assert::AreEqual(
                static_cast<int32_t>(eModbusErrorCategory::InvalidCrc),
                static_cast<int32_t>(cResult.GetError().GetCategory()));
        }

        TEST_METHOD(RtuBroadcastDoesNotWaitForResponse)
        {
            std::unique_ptr<CScriptedSerialTransport> pTransport =
                std::make_unique<CScriptedSerialTransport>();
            CScriptedSerialTransport* pRawTransport = pTransport.get();
            CRtuAdapter adapter(std::move(pTransport));
            CResult<SPdu, CModbusError> cRequest =
                pdu::MakeWriteSingleRegisterRequest(10, 0x1234);

            CResult<SPdu, CModbusError> cResult = adapter.Execute(0, cRequest.GetValue());
            Assert::IsTrue(cResult.HasValue());
            Assert::AreEqual<size_t>(8, pRawTransport->GetWrites().size());
            Assert::IsTrue(pRawTransport->IsReadEmpty());
        }

        TEST_METHOD(TcpAdapterHandlesFragmentedResponse)
        {
            std::unique_ptr<CScriptedTcpTransport> pTransport =
                std::make_unique<CScriptedTcpTransport>();
            CScriptedTcpTransport* pRawTransport = pTransport.get();
            pRawTransport->SetMaxRead(2);
            const std::vector<uint8_t> ARR_RESPONSE = MakeTcpResponse(1, 4, std::vector<uint8_t>{0x03, 0x02, 0x56, 0x78});
            pRawTransport->SetReads(ARR_RESPONSE);
            CTcpAdapter adapter(std::move(pTransport));
            CResult<SPdu, CModbusError> cRequest =
                pdu::MakeReadRequest(eFunctionCode::ReadHoldingRegisters, 20, 1);

            CResult<SPdu, CModbusError> cResult = adapter.Execute(4, cRequest.GetValue());
            Assert::IsTrue(cResult.HasValue());
            Assert::AreEqual(static_cast<uint8_t>(0x56), cResult.GetValue().Data[1]);
            Assert::AreEqual(static_cast<uint8_t>(0x78), cResult.GetValue().Data[2]);
            Assert::AreEqual<size_t>(12, pRawTransport->GetWrites().size());
            Assert::AreEqual(uint8_t{0}, pRawTransport->GetWrites()[2]);
            Assert::AreEqual(uint8_t{0}, pRawTransport->GetWrites()[3]);
            Assert::AreEqual(uint8_t{4}, pRawTransport->GetWrites()[6]);
        }

        TEST_METHOD(TcpAdapterDiscardsStaleTransaction)
        {
            std::unique_ptr<CScriptedTcpTransport> pTransport =
                std::make_unique<CScriptedTcpTransport>();
            CScriptedTcpTransport* pRawTransport = pTransport.get();
            const std::vector<uint8_t> ARR_STALE = MakeTcpResponse(65535, 1, std::vector<uint8_t>{0x03, 0x02, 0, 0});
            const std::vector<uint8_t> ARR_EXPECTED = MakeTcpResponse(1, 1, std::vector<uint8_t>{0x03, 0x02, 0x11, 0x22});
            pRawTransport->AppendReads(ARR_STALE);
            pRawTransport->AppendReads(ARR_EXPECTED);
            CTcpAdapter adapter(std::move(pTransport));
            CResult<SPdu, CModbusError> cRequest =
                pdu::MakeReadRequest(eFunctionCode::ReadHoldingRegisters, 0, 1);

            CResult<SPdu, CModbusError> cResult = adapter.Execute(1, cRequest.GetValue());
            Assert::IsTrue(cResult.HasValue());
            Assert::AreEqual(static_cast<uint8_t>(0x22), cResult.GetValue().Data[2]);
        }
    };

    TEST_CLASS(CModbusClientTests)
    {
    public:
        TEST_METHOD(ReadRetriesOnlyRetryableErrors)
        {
            std::unique_ptr<CScriptedAdapter> pAdapter = std::make_unique<CScriptedAdapter>();
            CScriptedAdapter* pRawAdapter = pAdapter.get();
            pRawAdapter->AddScript(CModbusError::CreateTimeout());
            pRawAdapter->AddScript(SPdu{eFunctionCode::ReadHoldingRegisters, {2, 0x00, 0x2A}});
            CModbusClient client(std::move(pAdapter));
            client.SetReadRetries(1);

            CResult<std::vector<uint16_t>, CModbusError> cResult =
                client.ReadHoldingRegisters(0, 1);
            Assert::IsTrue(cResult.HasValue());
            Assert::AreEqual<uint16_t>(42, cResult.GetValue()[0]);
            Assert::AreEqual<size_t>(2, pRawAdapter->GetExecuteCount());
        }

        TEST_METHOD(ProtocolErrorsAreNotRetried)
        {
            std::unique_ptr<CScriptedAdapter> pAdapter = std::make_unique<CScriptedAdapter>();
            CScriptedAdapter* pRawAdapter = pAdapter.get();
            pRawAdapter->AddScript(CModbusError{eModbusErrorCategory::Protocol, "bad packet"});
            CModbusClient client(std::move(pAdapter));
            client.SetReadRetries(5);

            CResult<std::vector<uint16_t>, CModbusError> cResult =
                client.ReadHoldingRegisters(0, 1);
            Assert::IsFalse(cResult.HasValue());
            Assert::AreEqual<size_t>(1, pRawAdapter->GetExecuteCount());
        }

        TEST_METHOD(WriteIsNeverRetried)
        {
            std::unique_ptr<CScriptedAdapter> pAdapter = std::make_unique<CScriptedAdapter>();
            CScriptedAdapter* pRawAdapter = pAdapter.get();
            pRawAdapter->AddScript(CModbusError::CreateTimeout());
            pRawAdapter->AddScript(
                SPdu{eFunctionCode::WriteSingleRegister, {0x00, 0x0A, 0x12, 0x34}});
            CModbusClient client(std::move(pAdapter));
            client.SetReadRetries(5);

            CResult<void, CModbusError> cResult = client.WriteSingleRegister(10, 0x1234);
            Assert::IsFalse(cResult.HasValue());
            Assert::AreEqual<size_t>(1, pRawAdapter->GetExecuteCount());
        }

        TEST_METHOD(BroadcastWriteDoesNotRequireResponseEcho)
        {
            std::unique_ptr<CScriptedAdapter> pAdapter = std::make_unique<CScriptedAdapter>();
            CScriptedAdapter* pRawAdapter = pAdapter.get();
            pRawAdapter->AddScript(SPdu{});
            CModbusClient client(std::move(pAdapter), 0);

            CResult<void, CModbusError> cResult = client.WriteSingleRegister(10, 0x1234);
            Assert::IsTrue(cResult.HasValue());
            Assert::AreEqual<size_t>(1, pRawAdapter->GetExecuteCount());
        }

        TEST_METHOD(WriteResponseMustEchoAddressAndValue)
        {
            std::unique_ptr<CScriptedAdapter> pAdapter = std::make_unique<CScriptedAdapter>();
            CScriptedAdapter* pRawAdapter = pAdapter.get();
            pRawAdapter->AddScript(
                SPdu{eFunctionCode::WriteSingleRegister, {0x00, 0x0B, 0x12, 0x34}});
            CModbusClient client(std::move(pAdapter));

            CResult<void, CModbusError> cResult = client.WriteSingleRegister(10, 0x1234);
            Assert::IsFalse(cResult.HasValue());
            Assert::AreEqual(
                static_cast<int32_t>(eModbusErrorCategory::Protocol),
                static_cast<int32_t>(cResult.GetError().GetCategory()));
        }
    };
} // namespace modubus::tests
