// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include <limits>

#include <RTI/time/HLAinteger64Time.h>

#include "time/arithmetic.h"
#include "time/octets.h"

namespace rti1516_2025
{
   class HLAinteger64TimeImpl
   {
   public:
      explicit HLAinteger64TimeImpl(Integer64 initial) : value(initial) {}

      Integer64 value;
   };

   namespace
   {
      Integer64 const INITIAL = 0;
      Integer64 const FINAL = std::numeric_limits<Integer64>::max();

      HLAinteger64Time const& sameType(LogicalTime const& time)
      {
         HLAinteger64Time const* const same = dynamic_cast<HLAinteger64Time const*>(&time);
         if (same == nullptr) {
            throw InvalidLogicalTime(L"not an HLAinteger64Time but an " + time.implementationName());
         }
         return *same;
      }

      Integer64 valueOf(LogicalTimeInterval const& interval)
      {
         HLAinteger64Interval const* const same = dynamic_cast<HLAinteger64Interval const*>(&interval);
         if (same == nullptr) {
            throw InvalidLogicalTimeInterval(
               L"not an interval of HLAinteger64Time but of " + interval.implementationName());
         }
         return same->getInterval();
      }
   }

   HLAinteger64Time::HLAinteger64Time() : _impl(new HLAinteger64TimeImpl(INITIAL)) {}

   HLAinteger64Time::HLAinteger64Time(Integer64 value) : _impl(new HLAinteger64TimeImpl(value)) {}

   HLAinteger64Time::HLAinteger64Time(LogicalTime const& value)
      : _impl(new HLAinteger64TimeImpl(sameType(value)._impl->value))
   {
   }

   HLAinteger64Time::HLAinteger64Time(HLAinteger64Time const& value)
      : LogicalTime(value), _impl(new HLAinteger64TimeImpl(value._impl->value))
   {
   }

   HLAinteger64Time::~HLAinteger64Time() noexcept
   {
      delete _impl;
   }

   void HLAinteger64Time::setInitial()
   {
      _impl->value = INITIAL;
   }

   bool HLAinteger64Time::isInitial() const
   {
      return _impl->value == INITIAL;
   }

   void HLAinteger64Time::setFinal()
   {
      _impl->value = FINAL;
   }

   bool HLAinteger64Time::isFinal() const
   {
      return _impl->value == FINAL;
   }

   HLAinteger64Time& HLAinteger64Time::operator=(LogicalTime const& value)
   {
      _impl->value = sameType(value)._impl->value;
      return *this;
   }

   HLAinteger64Time& HLAinteger64Time::operator=(HLAinteger64Time const& value)
   {
      _impl->value = value._impl->value;
      return *this;
   }

   LogicalTime& HLAinteger64Time::operator+=(LogicalTimeInterval const& addend)
   {
      _impl->value = microrti::internal::add(_impl->value, valueOf(addend));
      return *this;
   }

   LogicalTime& HLAinteger64Time::operator-=(LogicalTimeInterval const& subtrahend)
   {
      _impl->value = microrti::internal::subtract(_impl->value, valueOf(subtrahend));
      return *this;
   }

   bool HLAinteger64Time::operator>(LogicalTime const& value) const
   {
      return _impl->value > sameType(value)._impl->value;
   }

   bool HLAinteger64Time::operator<(LogicalTime const& value) const
   {
      return _impl->value < sameType(value)._impl->value;
   }

   bool HLAinteger64Time::operator==(LogicalTime const& value) const
   {
      return _impl->value == sameType(value)._impl->value;
   }

   bool HLAinteger64Time::operator>=(LogicalTime const& value) const
   {
      return _impl->value >= sameType(value)._impl->value;
   }

   bool HLAinteger64Time::operator<=(LogicalTime const& value) const
   {
      return _impl->value <= sameType(value)._impl->value;
   }

   VariableLengthData HLAinteger64Time::encode() const
   {
      return microrti::internal::encodeTime(static_cast<std::uint64_t>(_impl->value));
   }

   size_t HLAinteger64Time::encode(void* buffer, size_t bufferSize) const
   {
      return microrti::internal::encodeTime(static_cast<std::uint64_t>(_impl->value), buffer, bufferSize);
   }

   size_t HLAinteger64Time::encodedLength() const
   {
      return microrti::internal::TIME_LENGTH;
   }

   void HLAinteger64Time::decode(VariableLengthData const& encodedLogicalTime)
   {
      _impl->value = static_cast<Integer64>(microrti::internal::decodeTime(encodedLogicalTime));
   }

   void HLAinteger64Time::decode(void const* buffer, size_t bufferSize)
   {
      _impl->value = static_cast<Integer64>(microrti::internal::decodeTime(buffer, bufferSize));
   }

   std::wstring HLAinteger64Time::toString() const
   {
      return std::to_wstring(_impl->value);
   }

   std::wstring HLAinteger64Time::implementationName() const
   {
      return L"HLAinteger64Time";
   }

   Integer64 HLAinteger64Time::getTime() const
   {
      return _impl->value;
   }

   void HLAinteger64Time::setTime(Integer64 value)
   {
      _impl->value = value;
   }

   HLAinteger64Time::operator Integer64() const
   {
      return _impl->value;
   }
}
