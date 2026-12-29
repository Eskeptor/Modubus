#include "modubus/adapters/RtuAdapter.hpp"

#include "modubus/PduCodec.hpp"

namespace esk::modubus
{
    namespace
    {
        CResult<void, CModbusError> WriteAll(
            ISerialTransport& transport,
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
                    return CModbusError::CreateTransport("Serial transport made no write progress");
                }
                nOffset += cWritten.GetValue();
            }
            return CResult<void, CModbusError>::Success();
        }

        CResult<uint8_t, CModbusError> ReadOne(
            ISerialTransport& transport,
            std::chrono::milliseconds timeout)
        {
            uint8_t byValue = 0;
            CResult<size_t, CModbusError> cRead = transport.Read({&byValue, 1U}, timeout);
            if (!cRead)
            {
                return cRead.GetError();
            }
            if (cRead.GetValue() != 1U)
            {
                return CModbusError::CreateTimeout();
            }
            return byValue;
        }
    } // namespace

    CRtuAdapter::CRtuAdapter(std::unique_ptr<ISerialTransport> pTransport)
        : m_pTransport(std::move(pTransport))
    {

    }

    CRtuAdapter::~CRtuAdapter() = default;

    CResult<void, CModbusError> CRtuAdapter::Connect()
    {
        if (!m_pTransport)
        {
            return CModbusError::CreateInvalidArgument("RTU transport is null");
        }
        return m_pTransport->Connect();
    }

    void CRtuAdapter::Close() noexcept
    {
        if (m_pTransport)
        {
            m_pTransport->Close();
        }
    }

    bool CRtuAdapter::IsConnected() const noexcept
    {
        return m_pTransport && m_pTransport->IsConnected();
    }

    void CRtuAdapter::SetTimeouts(const STimeoutOptions& stTimeouts)
    {
        m_Timeouts = stTimeouts;
    }

    CResult<SPdu, CModbusError> CRtuAdapter::Execute(uint8_t byUnitId, const SPdu& stRequest)
    {
        if (!IsConnected())
        {
            return CModbusError::CreateConnection("RTU transport is not connected");
        }
        CResult<std::vector<uint8_t>, CModbusError> cEncoded = pdu::Encode(stRequest);
        if (!cEncoded)
        {
            return cEncoded.GetError();
        }

        std::vector<uint8_t> arrFrame;
        arrFrame.reserve(cEncoded.GetValue().size() + 3U);
        arrFrame.push_back(byUnitId);
        arrFrame.insert(arrFrame.end(), cEncoded.GetValue().begin(), cEncoded.GetValue().end());
        const uint16_t W_CRC = CalculateCrc16(std::span<const uint8_t>(arrFrame));
        arrFrame.push_back(static_cast<uint8_t>(W_CRC & 0xFFU));
        arrFrame.push_back(static_cast<uint8_t>(W_CRC >> 8U));

        CResult<void, CModbusError> cWriteResult = WriteAll(*m_pTransport, arrFrame, m_Timeouts.Write);
        if (!cWriteResult)
        {
            Close();
            return cWriteResult.GetError();
        }
        if (byUnitId == 0U)
        {
            return SPdu{};
        }
        CResult<SPdu, CModbusError> cResponse = ReadResponse(byUnitId, stRequest.Function);
        if (!cResponse &&
            cResponse.GetError().GetCategory() != eModbusErrorCategory::ModbusException)
        {
            Close();
        }
        return cResponse;
    }

    uint16_t CRtuAdapter::CalculateCrc16(std::span<const uint8_t> arrBytes) noexcept
    {
        uint16_t wCrc = 0xFFFFU;
        for (const uint8_t BY_BYTE : arrBytes)
        {
            wCrc ^= BY_BYTE;
            for (int32_t nBit = 0; nBit < 8; ++nBit)
            {
                wCrc = (wCrc & 1U) != 0U ?
                    static_cast<uint16_t>((wCrc >> 1U) ^ 0xA001U) :
                    static_cast<uint16_t>(wCrc >> 1U);
            }
        }
        return wCrc;
    }

    CResult<SPdu, CModbusError> CRtuAdapter::ReadResponse(
        uint8_t byExpectedUnitId,
        eFunctionCode eExpectedFunction)
    {
        std::vector<uint8_t> arrFrame;
        arrFrame.reserve(256U);
        CResult<uint8_t, CModbusError> cUnit = ReadOne(*m_pTransport, m_Timeouts.Read);
        if (!cUnit)
        {
            return cUnit.GetError();
        }
        CResult<uint8_t, CModbusError> cFunctionByte = ReadOne(*m_pTransport, m_Timeouts.Read);
        if (!cFunctionByte)
        {
            return cFunctionByte.GetError();
        }
        arrFrame.push_back(cUnit.GetValue());
        arrFrame.push_back(cFunctionByte.GetValue());

        if (cUnit.GetValue() != byExpectedUnitId)
        {
            return CModbusError{eModbusErrorCategory::Protocol, "RTU response unit ID does not match"};
        }

        const bool B_EXCEPTION = (cFunctionByte.GetValue() & 0x80U) != 0U;
        if (B_EXCEPTION)
        {
            if ((cFunctionByte.GetValue() & 0x7FU) != GetByte(eExpectedFunction))
            {
                return CModbusError{eModbusErrorCategory::Protocol, "RTU exception function does not match"};
            }
            CResult<uint8_t, CModbusError> cExceptionCode = ReadOne(*m_pTransport, m_Timeouts.Read);
            if (!cExceptionCode)
            {
                return cExceptionCode.GetError();
            }
            arrFrame.push_back(cExceptionCode.GetValue());
        }
        else if (cFunctionByte.GetValue() != GetByte(eExpectedFunction))
        {
            return CModbusError{eModbusErrorCategory::Protocol, "RTU response function does not match"};
        }
        else if (eExpectedFunction == eFunctionCode::ReadCoils ||
            eExpectedFunction == eFunctionCode::ReadDiscreteInputs ||
            eExpectedFunction == eFunctionCode::ReadHoldingRegisters ||
            eExpectedFunction == eFunctionCode::ReadInputRegisters)
        {
            CResult<uint8_t, CModbusError> cByteCount = ReadOne(*m_pTransport, m_Timeouts.Read);
            if (!cByteCount)
            {
                return cByteCount.GetError();
            }
            arrFrame.push_back(cByteCount.GetValue());
            for (size_t nIndex = 0; nIndex < cByteCount.GetValue(); ++nIndex)
            {
                CResult<uint8_t, CModbusError> cValue = ReadOne(*m_pTransport, m_Timeouts.Read);
                if (!cValue)
                {
                    return cValue.GetError();
                }
                arrFrame.push_back(cValue.GetValue());
            }
        }
        else
        {
            for (size_t nIndex = 0; nIndex < 4U; ++nIndex)
            {
                CResult<uint8_t, CModbusError> cValue = ReadOne(*m_pTransport, m_Timeouts.Read);
                if (!cValue)
                {
                    return cValue.GetError();
                }
                arrFrame.push_back(cValue.GetValue());
            }
        }

        for (size_t nIndex = 0; nIndex < 2U; ++nIndex)
        {
            CResult<uint8_t, CModbusError> cValue = ReadOne(*m_pTransport, m_Timeouts.Read);
            if (!cValue)
            {
                return cValue.GetError();
            }
            arrFrame.push_back(cValue.GetValue());
        }

        const uint16_t W_ACTUAL_CRC = static_cast<uint16_t>(arrFrame[arrFrame.size() - 2U] |
                                                                      (static_cast<uint16_t>(arrFrame.back()) << 8U));
        if (W_ACTUAL_CRC != CalculateCrc16(std::span<const uint8_t>(arrFrame).first(arrFrame.size() - 2U)))
        {
            return CModbusError{eModbusErrorCategory::InvalidCrc, "RTU response CRC is invalid"};
        }
        return pdu::Decode(std::span<const uint8_t>(arrFrame).subspan(1U, arrFrame.size() - 3U));
    }
} // namespace modubus
