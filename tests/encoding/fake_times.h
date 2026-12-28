// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// A logical time and an interval of the federate: a number of 64 bits, eight octets, most significant first.
// They can also misbehave. Only what the elements use does something.
#pragma once

#include <string>

#include <RTI/Exception.h>
#include <RTI/VariableLengthData.h>
#include <RTI/time/LogicalTime.h>
#include <RTI/time/LogicalTimeInterval.h>

#include "checks.h"

namespace encoding_tests
{
   enum class TimeFault { NONE, DOES_NOT_ENCODE, DOES_NOT_DECODE, INTERNAL_ERROR, IS_SHORTER };

   // What the two have in common; Base is LogicalTime or LogicalTimeInterval.
   template <class Base> class Fake : public Base
   {
   public:
      explicit Fake(Integer64 value, TimeFault fault = TimeFault::NONE) : value(value), fault(fault) {}

      VariableLengthData encode() const override
      {
         if (fault == TimeFault::DOES_NOT_ENCODE) {
            throw CouldNotEncode(L"no form");
         }
         return HLAinteger64BE(value).encode();
      }

      size_t encode(void*, size_t) const override { throw CouldNotEncode(L"not used"); }
      size_t encodedLength() const override { return fault == TimeFault::IS_SHORTER ? 4 : 8; }

      void decode(VariableLengthData const& encoded) override
      {
         if (fault == TimeFault::INTERNAL_ERROR) {
            throw InternalError(L"out of order");
         }
         if (fault == TimeFault::DOES_NOT_DECODE || encoded.size() < encodedLength()) {
            throw CouldNotDecode(L"not a time");
         }
         HLAinteger64BE number;
         if (fault == TimeFault::NONE) {
            number.decode(encoded);
         }
         value = number.get();
      }

      void decode(void const*, size_t) override { throw CouldNotDecode(L"not used"); }
      std::wstring toString() const override { return std::to_wstring(value); }
      std::wstring implementationName() const override { return L"Fake"; }

      Base& operator=(Base const&) override { return *this; }
      Base& operator+=(LogicalTimeInterval const&) override { return *this; }
      Base& operator-=(LogicalTimeInterval const&) override { return *this; }
      bool operator>(Base const&) const override { return false; }
      bool operator<(Base const&) const override { return false; }
      bool operator==(Base const&) const override { return false; }
      bool operator>=(Base const&) const override { return false; }
      bool operator<=(Base const&) const override { return false; }

      Integer64 value;
      TimeFault fault;
   };

   class FakeTime : public Fake<LogicalTime>
   {
   public:
      using Fake<LogicalTime>::Fake;
      using Fake<LogicalTime>::operator=;
      void setInitial() override {}
      bool isInitial() const override { return false; }
      void setFinal() override {}
      bool isFinal() const override { return false; }
   };

   class FakeInterval : public Fake<LogicalTimeInterval>
   {
   public:
      using Fake<LogicalTimeInterval>::Fake;
      using Fake<LogicalTimeInterval>::operator=;
      void setZero() override {}
      bool isZero() const override { return false; }
      void setEpsilon() override {}
      bool isEpsilon() const override { return false; }
      void setToDifference(LogicalTime const&, LogicalTime const&) override {}
   };
}
