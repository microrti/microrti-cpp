// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// What the tests of the logical times share.
#pragma once

#include <doctest.h>

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include <RTI/Exception.h>
#include <RTI/VariableLengthData.h>
#include <RTI/time/HLAfloat64Interval.h>
#include <RTI/time/HLAfloat64Time.h>
#include <RTI/time/HLAfloat64TimeFactory.h>
#include <RTI/time/HLAinteger64Interval.h>
#include <RTI/time/HLAinteger64Time.h>
#include <RTI/time/HLAinteger64TimeFactory.h>
#include <RTI/time/LogicalTime.h>
#include <RTI/time/LogicalTimeInterval.h>

namespace support
{
   inline std::string hex(void const* data, std::size_t size)
   {
      char const digits[] = "0123456789abcdef";
      unsigned char const* const octets = static_cast<unsigned char const*>(data);
      std::string text;
      for (std::size_t i = 0; i < size; ++i) {
         text.push_back(digits[octets[i] >> 4]);
         text.push_back(digits[octets[i] & 0xF]);
      }
      return text;
   }

   inline std::string hex(rti1516_2025::VariableLengthData const& data)
   {
      return hex(data.data(), data.size());
   }

   // The encoded form of a time or an interval.
   template <typename Value>
   std::string encoded(Value const& value)
   {
      return hex(value.encode());
   }

   inline std::vector<unsigned char> octets(std::string const& hexadecimal)
   {
      std::vector<unsigned char> result;
      for (std::size_t i = 0; i + 1 < hexadecimal.size(); i += 2) {
         result.push_back(static_cast<unsigned char>(std::stoi(hexadecimal.substr(i, 2), nullptr, 16)));
      }
      return result;
   }

   inline rti1516_2025::VariableLengthData data(std::string const& hexadecimal)
   {
      std::vector<unsigned char> const content = octets(hexadecimal);
      return rti1516_2025::VariableLengthData(content.data(), content.size());
   }

   inline double fromBits(std::uint64_t bits)
   {
      double value = 0.0;
      std::memcpy(&value, &bits, sizeof value);
      return value;
   }

   // What the operation leaves in the exception it throws, or nothing.
   template <typename Operation>
   std::wstring messageOf(Operation const& operation)
   {
      try {
         operation();
      } catch (rti1516_2025::Exception const& exception) {
         return exception.what();
      }
      return std::wstring();
   }
}
