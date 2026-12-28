// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The encoded form of the standardized time types: 64 bits, big endian (12.4, table 21).
#pragma once

#include <cstddef>
#include <cstdint>

#include <RTI/VariableLengthData.h>

namespace microrti
{
   namespace internal
   {
      std::size_t const TIME_LENGTH = 8;

      rti1516_2025::VariableLengthData encodeTime(std::uint64_t bits);

      // Writes the first octets of the buffer and returns how many. CouldNotEncode when it is too short.
      std::size_t encodeTime(std::uint64_t bits, void* buffer, std::size_t bufferSize);

      // An encoded value is these eight octets and nothing else: CouldNotDecode for any other length.
      std::uint64_t decodeTime(rti1516_2025::VariableLengthData const& data);

      // The size is that of the buffer, as for encodeTime: the octets after the value are not read.
      // CouldNotDecode when it is too short.
      std::uint64_t decodeTime(void const* buffer, std::size_t bufferSize);

      // A double as its 64 bits, sign of zero included, and back. The bits of a NaN are CouldNotDecode.
      std::uint64_t toBits(double value);
      double fromBits(std::uint64_t bits);
   }
}
