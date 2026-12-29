#include "modubus/adapters/TcpAdapter.hpp"

#include "modubus/PduCodec.hpp"

namespace esk::modubus
{
    namespace
    {
        uint16_t GetU16(std::span<const uint8_t> arrBytes, size_t nOffset)
        {
            return static_cast<uint16_t>((static_cast<uint16_t>(arrBytes[nOffset]) << 8U) |
                                          static_cast<uint16_t>(arrBytes[nOffset + 1U]));
        }

        CResult<void, CModbusError> WriteAll(
            ITcpTransport& transport,
            std::span<const uint8_t> arrBytes,
            std::chrono::milliseconds timeout)
        {
            size_t nOffset = 0;
            while (nOffset < arrBytes.size())
            {
                CResult<size_t, CModbusError> cWritten = transport.Write(arrBytes.subspan(nOffset), timeout);
                if (!cWritten)
                {
                    return cWritten.GetError();
                }
                if (cWritten.GetValue() == 0U)
                {
                    return CModbusError::CreateTransport("TCP transport made no write progress");
                }
                nOffset += cWritten.GetValue();
            }
            return CResult<void, CModbusError>::Success();
        }
    } // namespace

    CTcpAdapter::CTcpAdapter(std::unique_ptr<ITcpTransport> pTransport)
        : m_pTransport(std::move(pTransport))
    {

    }

    CTcpAdapter::~CTcpAdapter() = default;

    CResult<void, CModbusError> CTcpAdapter::Connect()
    {
        if (!m_pTransport)
        {
            return CModbusError::CreateInvalidArgument("TCP transport is null");
        }
        return m_pTransport->Connect(m_Timeouts.Connect);
    }

    void CTcpAdapter::Close() noexcept
    {
        if (m_pTransport)
        {
            m_pTransport->Close();
        }
    }

    bool CTcpAdapter::IsConnected() const noexcept
    {
        return m_pTransport && m_pTransport->IsConnected();
    }

    void CTcpAdapter::SetTimeouts(const STimeoutOptions& stTimeouts)
    {
        m_Timeouts = stTimeouts;
    }

    CResult<SPdu, CModbusError> CTcpAdapter::Execute(uint8_t byUnitId, const SPdu& stRequest)
    {
        if (!IsConnected())
        {
            return CModbusError::CreateConnection("TCP transport is not connected");
        }
        CResult<std::vector<uint8_t>, CModbusError> cEncoded = pdu::Encode(stRequest);
        if (!cEncoded)
        {
            return cEncoded.GetError();
        }

        const uint16_t W_TRANSACTION_ID = ++m_NextTransactionId;
        std::vector<uint8_t> arrAdu;
        arrAdu.reserve(7U + cEncoded.GetValue().size());
        arrAdu.push_back(static_cast<uint8_t>(W_TRANSACTION_ID >> 8U));
        arrAdu.push_back(static_cast<uint8_t>(W_TRANSACTION_ID & 0xFFU));
        arrAdu.push_back(0U);
        arrAdu.push_back(0U);
        const uint16_t W_LENGTH = static_cast<uint16_t>(cEncoded.GetValue().size() + 1U);
        arrAdu.push_back(static_cast<uint8_t>(W_LENGTH >> 8U));
        arrAdu.push_back(static_cast<uint8_t>(W_LENGTH & 0xFFU));
        arrAdu.push_back(byUnitId);
        arrAdu.insert(arrAdu.end(), cEncoded.GetValue().begin(), cEncoded.GetValue().end());

        CResult<void, CModbusError> cWritten = WriteAll(*m_pTransport, arrAdu, m_Timeouts.Write);
        if (!cWritten)
        {
            Close();
            return cWritten.GetError();
        }

        while (true)
        {
            CResult<std::vector<uint8_t>, CModbusError> cResponseAdu = ReadAdu();
            if (!cResponseAdu)
            {
                Close();
                return cResponseAdu.GetError();
            }
            if (GetU16(cResponseAdu.GetValue(), 0U) != W_TRANSACTION_ID)
            {
                continue;
            }
            if (GetU16(cResponseAdu.GetValue(), 2U) != 0U)
            {
                Close();
                return CModbusError{eModbusErrorCategory::Protocol, "TCP protocol identifier is not zero"};
            }
            if (cResponseAdu.GetValue()[6] != byUnitId)
            {
                Close();
                return CModbusError{eModbusErrorCategory::Protocol, "TCP response unit ID does not match"};
            }
            CResult<SPdu, CModbusError> cPduResult =
                pdu::Decode(std::span<const uint8_t>(cResponseAdu.GetValue()).subspan(7));
            if (!cPduResult &&
                cPduResult.GetError().GetCategory() != eModbusErrorCategory::ModbusException)
            {
                Close();
            }
            return cPduResult;
        }
    }

    CResult<std::vector<uint8_t>, CModbusError> CTcpAdapter::ReadAdu()
    {
        CResult<std::vector<uint8_t>, CModbusError> cHeader = ReadExact(7U);
        if (!cHeader)
        {
            return cHeader.GetError();
        }
        const uint16_t W_LENGTH = GetU16(cHeader.GetValue(), 4U);
        if (W_LENGTH < 2U ||
            W_LENGTH > 254U)
        {
            return CModbusError{eModbusErrorCategory::InvalidFrame, "TCP MBAP length is outside 2 to 254"};
        }
        CResult<std::vector<uint8_t>, CModbusError> cBody = ReadExact(static_cast<size_t>(W_LENGTH - 1U));
        if (!cBody)
        {
            return cBody.GetError();
        }
        std::vector<uint8_t> arrAdu = std::move(cHeader.GetValue());
        arrAdu.insert(arrAdu.end(), cBody.GetValue().begin(), cBody.GetValue().end());
        return arrAdu;
    }

    CResult<std::vector<uint8_t>, CModbusError> CTcpAdapter::ReadExact(size_t nSize)
    {
        std::vector<uint8_t> arrBytes(nSize);
        size_t nOffset = 0;
        while (nOffset < nSize)
        {
            CResult<size_t, CModbusError> cRead =
                m_pTransport->Read(std::span<uint8_t>(arrBytes).subspan(nOffset), m_Timeouts.Read);
            if (!cRead)
            {
                return cRead.GetError();
            }
            if (cRead.GetValue() == 0U)
            {
                return CModbusError::CreateTimeout();
            }
            nOffset += cRead.GetValue();
        }
        return arrBytes;
    }
} // namespace modubus
