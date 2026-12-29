#include <utility>

#include "modubus/PduCodec.hpp"

namespace esk::modubus::pdu
{
    namespace
    {
        constexpr size_t MAX_PDU_SIZE = 253;

        uint16_t GetU16(std::span<const uint8_t> arrBytes, size_t nOffset) noexcept
        {
            return static_cast<uint16_t>((static_cast<uint16_t>(arrBytes[nOffset]) << 8U) |
                                              static_cast<uint16_t>(arrBytes[nOffset + 1U]));
        }

        void PutU16(std::vector<uint8_t>& arrBytes, uint16_t wValue)
        {
            arrBytes.push_back(static_cast<uint8_t>(wValue >> 8U));
            arrBytes.push_back(static_cast<uint8_t>(wValue & 0xFFU));
        }

        CResult<void, CModbusError> ValidateRead(
            eFunctionCode eFunction,
            uint16_t wAddress,
            uint16_t wQuantity)
        {
            const bool B_IS_BIT = eFunction == eFunctionCode::ReadCoils || eFunction == eFunctionCode::ReadDiscreteInputs;
            const uint16_t W_MAXIMUM = B_IS_BIT ? 2000U : 125U;
            const bool B_IS_READ = B_IS_BIT ||
                eFunction == eFunctionCode::ReadHoldingRegisters ||
                eFunction == eFunctionCode::ReadInputRegisters;

            if (!B_IS_READ)
            {
                return CModbusError::CreateInvalidArgument("Function code is not a Modbus read function");
            }
            if (wQuantity == 0U ||
                wQuantity > W_MAXIMUM)
            {
                return CModbusError::CreateInvalidArgument("Requested quantity is outside the Modbus limit");
            }
            if (wAddress > 0xFFFFU - (wQuantity - 1U))
            {
                return CModbusError::CreateInvalidArgument("Address range exceeds 65535");
            }
            return CResult<void, CModbusError>::Success();
        }

        bool IsExpectedFunction(const SPdu& stResponse, eFunctionCode eExpected) noexcept
        {
            return stResponse.Function == eExpected;
        }
    } // namespace

    CResult<std::vector<uint8_t>, CModbusError> Encode(const SPdu& stPdu)
    {
        if (stPdu.Data.size() >= MAX_PDU_SIZE)
        {
            return CModbusError::CreateInvalidArgument("PDU exceeds 253 bytes");
        }
        std::vector<uint8_t> arrEncoded;
        arrEncoded.reserve(stPdu.Data.size() + 1U);
        arrEncoded.push_back(GetByte(stPdu.Function));
        arrEncoded.insert(arrEncoded.end(), stPdu.Data.begin(), stPdu.Data.end());
        return arrEncoded;
    }

    CResult<SPdu, CModbusError> Decode(std::span<const uint8_t> arrBytes)
    {
        if (arrBytes.empty() ||
            arrBytes.size() > MAX_PDU_SIZE)
        {
            return CModbusError::CreateInvalidArgument("PDU length must be between 1 and 253 bytes");
        }
        if ((arrBytes[0] & 0x80U) != 0U)
        {
            if (arrBytes.size() != 2U)
            {
                return CModbusError{eModbusErrorCategory::Protocol, "Malformed Modbus exception response"};
            }
            return CModbusError::CreateException(static_cast<eModbusExceptionCode>(arrBytes[1]));
        }
        return SPdu{ static_cast<eFunctionCode>(arrBytes[0]), std::vector<uint8_t>(arrBytes.begin() + 1, arrBytes.end()) };
    }

    CResult<SPdu, CModbusError> MakeReadRequest(
        eFunctionCode eFunction,
        uint16_t wAddress,
        uint16_t wQuantity)
    {
        CResult<void, CModbusError> cValidation = ValidateRead(eFunction, wAddress, wQuantity);
        if (!cValidation)
        {
            return cValidation.GetError();
        }
        std::vector<uint8_t> arrData;
        PutU16(arrData, wAddress);
        PutU16(arrData, wQuantity);
        return SPdu{ eFunction, std::move(arrData) };
    }

    CResult<SPdu, CModbusError> MakeWriteSingleRegisterRequest(uint16_t wAddress, uint16_t wValue)
    {
        std::vector<uint8_t> arrData;
        PutU16(arrData, wAddress);
        PutU16(arrData, wValue);
        return SPdu{ eFunctionCode::WriteSingleRegister, std::move(arrData) };
    }

    CResult<SPdu, CModbusError> MakeWriteSingleCoilRequest(uint16_t wAddress, bool bValue)
    {
        std::vector<uint8_t> arrData;
        PutU16(arrData, wAddress);
        PutU16(arrData, bValue ? 0xFF00U : 0x0000U);
        return SPdu{ eFunctionCode::WriteSingleCoil, std::move(arrData) };
    }

    CResult<SPdu, CModbusError> MakeWriteMultipleCoilsRequest(
        uint16_t wAddress,
        std::span<const bool> arrValues)
    {
        if (arrValues.empty() ||
            arrValues.size() > 1968U)
        {
            return CModbusError::CreateInvalidArgument("Coil quantity must be between 1 and 1968");
        }
        if (wAddress > 0xFFFFU - (arrValues.size() - 1U))
        {
            return CModbusError::CreateInvalidArgument("Coil address range exceeds 65535");
        }

        const size_t N_BYTE_COUNT = (arrValues.size() + 7U) / 8U;
        std::vector<uint8_t> arrData;
        arrData.reserve(5U + N_BYTE_COUNT);
        PutU16(arrData, wAddress);
        PutU16(arrData, static_cast<uint16_t>(arrValues.size()));
        arrData.push_back(static_cast<uint8_t>(N_BYTE_COUNT));
        arrData.resize(arrData.size() + N_BYTE_COUNT, 0U);

        const size_t N_VALUE_OFFSET = 5U;
        for (size_t nIndex = 0; nIndex < arrValues.size(); ++nIndex)
        {
            if (arrValues[nIndex])
            {
                arrData[N_VALUE_OFFSET + nIndex / 8U] |= static_cast<uint8_t>(1U << (nIndex % 8U));
            }
        }
        return SPdu{ eFunctionCode::WriteMultipleCoils, std::move(arrData) };
    }

    CResult<SPdu, CModbusError> MakeWriteMultipleRegistersRequest(
        uint16_t wAddress,
        std::span<const uint16_t> arrValues)
    {
        if (arrValues.empty() ||
            arrValues.size() > 123U)
        {
            return CModbusError::CreateInvalidArgument("Register quantity must be between 1 and 123");
        }
        if (wAddress > 0xFFFFU - (arrValues.size() - 1U))
        {
            return CModbusError::CreateInvalidArgument("Register address range exceeds 65535");
        }

        std::vector<uint8_t> arrData;
        arrData.reserve(5U + arrValues.size() * 2U);
        PutU16(arrData, wAddress);
        PutU16(arrData, static_cast<uint16_t>(arrValues.size()));
        arrData.push_back(static_cast<uint8_t>(arrValues.size() * 2U));
        for (const uint16_t W_VALUE : arrValues)
        {
            PutU16(arrData, W_VALUE);
        }
        return SPdu{ eFunctionCode::WriteMultipleRegisters, std::move(arrData) };
    }

    CResult<std::vector<bool>, CModbusError> DecodeBits(const SPdu& stResponse, size_t nRequestedCount)
    {
        if (stResponse.Function != eFunctionCode::ReadCoils &&
            stResponse.Function != eFunctionCode::ReadDiscreteInputs)
        {
            return CModbusError{eModbusErrorCategory::Protocol, "Unexpected function code in bit response"};
        }
        if (stResponse.Data.empty())
        {
            return CModbusError{eModbusErrorCategory::Protocol, "Bit response is missing byte count"};
        }
        const size_t N_BYTE_COUNT = stResponse.Data[0];
        const size_t N_EXPECTED_BYTE_COUNT = (nRequestedCount + 7U) / 8U;
        if (N_BYTE_COUNT != N_EXPECTED_BYTE_COUNT ||
            stResponse.Data.size() != N_BYTE_COUNT + 1U)
        {
            return CModbusError{eModbusErrorCategory::Protocol, "Bit response has an invalid byte count"};
        }

        std::vector<bool> arrValues;
        arrValues.reserve(nRequestedCount);
        for (size_t nIndex = 0; nIndex < nRequestedCount; ++nIndex)
        {
            arrValues.push_back((stResponse.Data[1U + nIndex / 8U] & (1U << (nIndex % 8U))) != 0U);
        }
        return arrValues;
    }

    CResult<std::vector<uint16_t>, CModbusError> DecodeRegisters(
        const SPdu& stResponse,
        size_t nRequestedCount)
    {
        if (stResponse.Function != eFunctionCode::ReadHoldingRegisters &&
            stResponse.Function != eFunctionCode::ReadInputRegisters)
        {
            return CModbusError{eModbusErrorCategory::Protocol, "Unexpected function code in register response"};
        }
        if (stResponse.Data.empty())
        {
            return CModbusError{eModbusErrorCategory::Protocol, "Register response is missing byte count"};
        }
        const size_t N_BYTE_COUNT = stResponse.Data[0];
        const size_t N_EXPECTED_BYTE_COUNT = nRequestedCount * 2U;
        if (N_BYTE_COUNT != N_EXPECTED_BYTE_COUNT ||
            stResponse.Data.size() != N_BYTE_COUNT + 1U)
        {
            return CModbusError{eModbusErrorCategory::Protocol, "Register response has an invalid byte count"};
        }

        std::vector<uint16_t> arrValues;
        arrValues.reserve(nRequestedCount);
        for (size_t nIndex = 0; nIndex < nRequestedCount; ++nIndex)
        {
            arrValues.push_back(GetU16(stResponse.Data, 1U + nIndex * 2U));
        }
        return arrValues;
    }

    CResult<void, CModbusError> ValidateWriteResponse(
        const SPdu& stResponse,
        eFunctionCode eFunction,
        uint16_t wAddress,
        std::optional<uint16_t> wExpectedValue)
    {
        if (!IsExpectedFunction(stResponse, eFunction) ||
            stResponse.Data.size() != 4U)
        {
            return CModbusError{eModbusErrorCategory::Protocol, "Write response is malformed"};
        }
        if (GetU16(stResponse.Data, 0U) != wAddress)
        {
            return CModbusError{eModbusErrorCategory::Protocol, "Write response address does not match"};
        }
        if (wExpectedValue &&
            GetU16(stResponse.Data, 2U) != *wExpectedValue)
        {
            return CModbusError{eModbusErrorCategory::Protocol, "Write response value does not match"};
        }
        return CResult<void, CModbusError>::Success();
    }
} // namespace modubus::pdu
