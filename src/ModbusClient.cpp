#include "modubus/ModbusClient.hpp"
#include "modubus/PduCodec.hpp"

namespace esk::modubus
{
    CModbusClient::CModbusClient(std::unique_ptr<IModbusAdapter> pAdapter, uint8_t byDefaultUnitId)
        : m_pAdapter(std::move(pAdapter))
        , m_DefaultUnitId(byDefaultUnitId)
    {

    }

    CResult<void, CModbusError> CModbusClient::Connect()
    {
        if (!m_pAdapter)
        {
            return CModbusError::CreateInvalidArgument("Modbus adapter is null");
        }
        return m_pAdapter->Connect();
    }

    void CModbusClient::Close() noexcept
    {
        if (m_pAdapter)
        {
            m_pAdapter->Close();
        }
    }

    bool CModbusClient::IsConnected() const noexcept
    {
        return m_pAdapter && m_pAdapter->IsConnected();
    }

    void CModbusClient::SetTimeouts(const STimeoutOptions& stTimeouts)
    {
        if (m_pAdapter)
        {
            m_pAdapter->SetTimeouts(stTimeouts);
        }
    }

    void CModbusClient::SetReadRetries(size_t nCount) noexcept
    {
        m_RetryOptions.ReadRetries = nCount;
    }

    CResult<std::vector<bool>, CModbusError> CModbusClient::ReadCoils(
        uint16_t wAddress,
        uint16_t wQuantity)
    {
        CResult<SPdu, CModbusError> cResponse = ExecuteRead(eFunctionCode::ReadCoils, wAddress, wQuantity);
        if (!cResponse)
        {
            return cResponse.GetError();
        }
        return pdu::DecodeBits(cResponse.GetValue(), wQuantity);
    }

    CResult<std::vector<bool>, CModbusError> CModbusClient::ReadDiscreteInputs(
        uint16_t wAddress,
        uint16_t wQuantity)
    {
        CResult<SPdu, CModbusError> cResponse = ExecuteRead(eFunctionCode::ReadDiscreteInputs, wAddress, wQuantity);
        if (!cResponse)
        {
            return cResponse.GetError();
        }
        return pdu::DecodeBits(cResponse.GetValue(), wQuantity);
    }

    CResult<std::vector<uint16_t>, CModbusError> CModbusClient::ReadHoldingRegisters(
        uint16_t wAddress,
        uint16_t wQuantity)
    {
        CResult<SPdu, CModbusError> cResponse = ExecuteRead(eFunctionCode::ReadHoldingRegisters, wAddress, wQuantity);
        if (!cResponse)
        {
            return cResponse.GetError();
        }
        return pdu::DecodeRegisters(cResponse.GetValue(), wQuantity);
    }

    CResult<std::vector<uint16_t>, CModbusError> CModbusClient::ReadInputRegisters(
        uint16_t wAddress,
        uint16_t wQuantity)
    {
        CResult<SPdu, CModbusError> cResponse = ExecuteRead(eFunctionCode::ReadInputRegisters, wAddress, wQuantity);
        if (!cResponse)
        {
            return cResponse.GetError();
        }
        return pdu::DecodeRegisters(cResponse.GetValue(), wQuantity);
    }

    CResult<void, CModbusError> CModbusClient::WriteSingleCoil(uint16_t wAddress, bool bValue)
    {
        CResult<SPdu, CModbusError> cRequest = pdu::MakeWriteSingleCoilRequest(wAddress, bValue);
        if (!cRequest)
        {
            return cRequest.GetError();
        }
        CResult<SPdu, CModbusError> cResponse = ExecuteWrite(cRequest.GetValue());
        if (!cResponse)
        {
            return cResponse.GetError();
        }
        if (m_DefaultUnitId == 0U)
        {
            return CResult<void, CModbusError>::Success();
        }
        return pdu::ValidateWriteResponse(
            cResponse.GetValue(),
            eFunctionCode::WriteSingleCoil,
            wAddress,
            static_cast<uint16_t>(bValue ? 0xFF00U : 0x0000U));
    }

    CResult<void, CModbusError> CModbusClient::WriteSingleRegister(uint16_t wAddress, uint16_t wValue)
    {
        CResult<SPdu, CModbusError> cRequest = pdu::MakeWriteSingleRegisterRequest(wAddress, wValue);
        if (!cRequest)
        {
            return cRequest.GetError();
        }
        CResult<SPdu, CModbusError> cResponse = ExecuteWrite(cRequest.GetValue());
        if (!cResponse)
        {
            return cResponse.GetError();
        }
        if (m_DefaultUnitId == 0U)
        {
            return CResult<void, CModbusError>::Success();
        }
        return pdu::ValidateWriteResponse(cResponse.GetValue(), eFunctionCode::WriteSingleRegister, wAddress, wValue);
    }

    CResult<void, CModbusError> CModbusClient::WriteMultipleCoils(
        uint16_t wAddress,
        std::span<const bool> arrValues)
    {
        CResult<SPdu, CModbusError> cRequest = pdu::MakeWriteMultipleCoilsRequest(wAddress, arrValues);
        if (!cRequest)
        {
            return cRequest.GetError();
        }
        CResult<SPdu, CModbusError> cResponse = ExecuteWrite(cRequest.GetValue());
        if (!cResponse)
        {
            return cResponse.GetError();
        }
        if (m_DefaultUnitId == 0U)
        {
            return CResult<void, CModbusError>::Success();
        }
        return pdu::ValidateWriteResponse(
            cResponse.GetValue(),
            eFunctionCode::WriteMultipleCoils,
            wAddress,
            static_cast<uint16_t>(arrValues.size()));
    }

    CResult<void, CModbusError> CModbusClient::WriteMultipleRegisters(
        uint16_t wAddress,
        std::span<const uint16_t> arrValues)
    {
        CResult<SPdu, CModbusError> cRequest = pdu::MakeWriteMultipleRegistersRequest(wAddress, arrValues);
        if (!cRequest)
        {
            return cRequest.GetError();
        }
        CResult<SPdu, CModbusError> cResponse = ExecuteWrite(cRequest.GetValue());
        if (!cResponse)
        {
            return cResponse.GetError();
        }
        if (m_DefaultUnitId == 0U)
        {
            return CResult<void, CModbusError>::Success();
        }
        return pdu::ValidateWriteResponse(
            cResponse.GetValue(),
            eFunctionCode::WriteMultipleRegisters,
            wAddress,
            static_cast<uint16_t>(arrValues.size()));
    }

    void CModbusClient::SetDefaultUnitId(uint8_t byUnitId) noexcept
    {
        m_DefaultUnitId = byUnitId;
    }

    uint8_t CModbusClient::GetDefaultUnitId() const noexcept
    {
        return m_DefaultUnitId;
    }

    CResult<SPdu, CModbusError> CModbusClient::ExecuteRead(
        eFunctionCode eFunction,
        uint16_t wAddress,
        uint16_t wQuantity)
    {
        CResult<SPdu, CModbusError> cRequest = pdu::MakeReadRequest(eFunction, wAddress, wQuantity);
        if (!cRequest)
        {
            return cRequest.GetError();
        }
        if (!m_pAdapter)
        {
            return CModbusError::CreateInvalidArgument("Modbus adapter is null");
        }

        for (size_t nAttempt = 0;; ++nAttempt)
        {
            CResult<SPdu, CModbusError> cResult = m_pAdapter->Execute(m_DefaultUnitId, cRequest.GetValue());
            if (cResult ||
                nAttempt >= m_RetryOptions.ReadRetries ||
                !IsRetryable(cResult.GetError()))
            {
                return cResult;
            }
            m_pAdapter->Close();
            CResult<void, CModbusError> cConnected = m_pAdapter->Connect();
            if (!cConnected)
            {
                return cConnected.GetError();
            }
        }
    }

    CResult<SPdu, CModbusError> CModbusClient::ExecuteWrite(const SPdu& stRequest)
    {
        if (!m_pAdapter)
        {
            return CModbusError::CreateInvalidArgument("Modbus adapter is null");
        }
        return m_pAdapter->Execute(m_DefaultUnitId, stRequest);
    }

    bool CModbusClient::IsRetryable(const CModbusError& cError) noexcept
    {
        return cError.GetCategory() == eModbusErrorCategory::Timeout ||
            cError.GetCategory() == eModbusErrorCategory::Transport ||
            cError.GetCategory() == eModbusErrorCategory::Connection;
    }

} // namespace modubus
