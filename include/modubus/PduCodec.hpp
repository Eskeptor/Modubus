/**
 * @file	    ISerialTransport.hpp
 * @author	    yc.jeon (Eskeptor)
 * @version     1.0.0
 * @date        2026.12.29
 */

#pragma once

#include <optional>

#include "modubus/ModbusTypes.hpp"

namespace esk::modubus::pdu
{
    CResult<std::vector<uint8_t>, CModbusError> Encode(const SPdu& stPdu);
    CResult<SPdu, CModbusError> Decode(std::span<const uint8_t> arrBytes);

    CResult<SPdu, CModbusError> MakeReadRequest(
        eFunctionCode eFunction,
        uint16_t wAddress,
        uint16_t wQuantity);
    CResult<SPdu, CModbusError> MakeWriteSingleRegisterRequest(uint16_t wAddress, uint16_t wValue);
    CResult<SPdu, CModbusError> MakeWriteSingleCoilRequest(uint16_t wAddress, bool bValue);
    CResult<SPdu, CModbusError> MakeWriteMultipleCoilsRequest(
        uint16_t wAddress,
        std::span<const bool> arrValues);
    CResult<SPdu, CModbusError> MakeWriteMultipleRegistersRequest(
        uint16_t wAddress,
        std::span<const uint16_t> arrValues);

    CResult<std::vector<bool>, CModbusError> DecodeBits(
        const SPdu& stResponse,
        size_t nRequestedCount);
    CResult<std::vector<uint16_t>, CModbusError> DecodeRegisters(
        const SPdu& stResponse,
        size_t nRequestedCount);
    CResult<void, CModbusError> ValidateWriteResponse(
        const SPdu& stResponse,
        eFunctionCode eFunction,
        uint16_t wAddress,
        std::optional<uint16_t> wExpectedValue = std::nullopt);
} // namespace modubus::pdu
