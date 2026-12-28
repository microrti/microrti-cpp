// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "time/octets.h"

#include <cmath>
#include <cstring>
#include <limits>
#include <string>

#include <RTI/Exception.h>

namespace microrti
{
   namespace internal
   {
      namespace
      {
         void write(std::uint64_t bits, unsigned char* octets)
         {
            for (std::size_t i = 0; i < TIME_LENGTH; ++i) {
               octets[i] = static_cast<unsigned char>(bits >> (8 * (TIME_LENGTH - 1 - i)));
            }
         }

         std::wstring expected(std::size_t length)
         {
            return L"a logical time or interval has 8 octets, not " + std::to_wstring(length);
         }
      }

      rti1516_2025::VariableLengthData encodeTime(std::uint64_t bits)
      {
         unsigned char octets[TIME_LENGTH];
         write(bits, octets);
         return rti1516_2025::VariableLengthData(octets, sizeof octets);
      }

      std::size_t encodeTime(std::uint64_t bits, void* buffer, std::size_t bufferSize)
      {
         if (buffer == nullptr) {
            throw rti1516_2025::CouldNotEncode(L"the buffer is null");
         }
         if (bufferSize < TIME_LENGTH) {
            throw rti1516_2025::CouldNotEncode(expected(bufferSize));
         }
         write(bits, static_cast<unsigned char*>(buffer));
         return TIME_LENGTH;
      }

      std::uint64_t decodeTime(rti1516_2025::VariableLengthData const& data)
      {
         if (data.size() != TIME_LENGTH) {
            throw rti1516_2025::CouldNotDecode(expected(data.size()));
         }
         return decodeTime(data.data(), data.size());
      }

      std::uint64_t decodeTime(void const* buffer, std::size_t bufferSize)
      {
         if (buffer == nullptr) {
            throw rti1516_2025::CouldNotDecode(L"the buffer is null");
         }
         if (bufferSize < TIME_LENGTH) {
            throw rti1516_2025::CouldNotDecode(expected(bufferSize));
         }
         unsigned char const* const octets = static_cast<unsigned char const*>(buffer);
         std::uint64_t bits = 0;
         for (std::size_t i = 0; i < TIME_LENGTH; ++i) {
            bits = (bits << 8) | octets[i];
         }
         return bits;
      }

      static_assert(sizeof(double) == sizeof(std::uint64_t) && std::numeric_limits<double>::is_iec559,
         "HLAfloat64Time is a double of IEEE 754");

      std::uint64_t toBits(double value)
      {
         std::uint64_t bits = 0;
         std::memcpy(&bits, &value, sizeof bits);
         return bits;
      }

      double fromBits(std::uint64_t bits)
      {
         double value = 0.0;
         std::memcpy(&value, &bits, sizeof value);
         if (std::isnan(value)) {
            throw rti1516_2025::CouldNotDecode(L"a logical time or interval cannot be NaN");
         }
         return value;
      }
   }
}
