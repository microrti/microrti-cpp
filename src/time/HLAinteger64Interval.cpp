// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include <RTI/time/HLAinteger64Interval.h>
#include <RTI/time/HLAinteger64Time.h>

#include "time/arithmetic.h"
#include "time/octets.h"

namespace rti1516_2025
{
   class HLAinteger64IntervalImpl
   {
   public:
      explicit HLAinteger64IntervalImpl(Integer64 initial) : value(initial) {}

      Integer64 value;
   };

   namespace
   {
      Integer64 const ZERO = 0;
      Integer64 const EPSILON = 1;

      HLAinteger64Interval const& sameType(LogicalTimeInterval const& interval)
      {
         HLAinteger64Interval const* const same = dynamic_cast<HLAinteger64Interval const*>(&interval);
         if (same == nullptr) {
            throw InvalidLogicalTimeInterval(
               L"not an interval of HLAinteger64Time but of " + interval.implementationName());
         }
         return *same;
      }

      Integer64 valueOf(LogicalTime const& time)
      {
         HLAinteger64Time const* const same = dynamic_cast<HLAinteger64Time const*>(&time);
         if (same == nullptr) {
            throw InvalidLogicalTime(L"not an HLAinteger64Time but an " + time.implementationName());
         }
         return same->getTime();
      }
   }

   HLAinteger64Interval::HLAinteger64Interval() : _impl(new HLAinteger64IntervalImpl(ZERO)) {}

   HLAinteger64Interval::HLAinteger64Interval(HLAinteger64Interval const& rhs)
      : LogicalTimeInterval(rhs), _impl(new HLAinteger64IntervalImpl(rhs._impl->value))
   {
   }

   HLAinteger64Interval::HLAinteger64Interval(LogicalTimeInterval const& rhs)
      : _impl(new HLAinteger64IntervalImpl(sameType(rhs)._impl->value))
   {
   }

   HLAinteger64Interval::HLAinteger64Interval(Integer64 value) : _impl(new HLAinteger64IntervalImpl(value)) {}

   HLAinteger64Interval::~HLAinteger64Interval() noexcept
   {
      delete _impl;
   }

   void HLAinteger64Interval::setZero()
   {
      _impl->value = ZERO;
   }

   bool HLAinteger64Interval::isZero() const
   {
      return _impl->value == ZERO;
   }

   void HLAinteger64Interval::setEpsilon()
   {
      _impl->value = EPSILON;
   }

   bool HLAinteger64Interval::isEpsilon() const
   {
      return _impl->value == EPSILON;
   }

   HLAinteger64Interval& HLAinteger64Interval::operator=(LogicalTimeInterval const& value)
   {
      _impl->value = sameType(value)._impl->value;
      return *this;
   }

   HLAinteger64Interval& HLAinteger64Interval::operator=(HLAinteger64Interval const& value)
   {
      _impl->value = value._impl->value;
      return *this;
   }

   LogicalTimeInterval& HLAinteger64Interval::operator+=(LogicalTimeInterval const& addend)
   {
      _impl->value = microrti::internal::add(_impl->value, sameType(addend)._impl->value);
      return *this;
   }

   LogicalTimeInterval& HLAinteger64Interval::operator-=(LogicalTimeInterval const& subtrahend)
   {
      _impl->value = microrti::internal::subtract(_impl->value, sameType(subtrahend)._impl->value);
      return *this;
   }

   bool HLAinteger64Interval::operator>(LogicalTimeInterval const& value) const
   {
      return _impl->value > sameType(value)._impl->value;
   }

   bool HLAinteger64Interval::operator<(LogicalTimeInterval const& value) const
   {
      return _impl->value < sameType(value)._impl->value;
   }

   bool HLAinteger64Interval::operator==(LogicalTimeInterval const& value) const
   {
      return _impl->value == sameType(value)._impl->value;
   }

   bool HLAinteger64Interval::operator>=(LogicalTimeInterval const& value) const
   {
      return _impl->value >= sameType(value)._impl->value;
   }

   bool HLAinteger64Interval::operator<=(LogicalTimeInterval const& value) const
   {
      return _impl->value <= sameType(value)._impl->value;
   }

   // Signed: negative when the subtrahend is the later time, so that adding it to the subtrahend gives the
   // minuend back. The standard does not say, beyond the names of the parameters.
   void HLAinteger64Interval::setToDifference(LogicalTime const& minuend, LogicalTime const& subtrahend)
   {
      _impl->value = microrti::internal::subtract(valueOf(minuend), valueOf(subtrahend));
   }

   VariableLengthData HLAinteger64Interval::encode() const
   {
      return microrti::internal::encodeTime(static_cast<std::uint64_t>(_impl->value));
   }

   size_t HLAinteger64Interval::encode(void* buffer, size_t bufferSize) const
   {
      return microrti::internal::encodeTime(static_cast<std::uint64_t>(_impl->value), buffer, bufferSize);
   }

   size_t HLAinteger64Interval::encodedLength() const
   {
      return microrti::internal::TIME_LENGTH;
   }

   void HLAinteger64Interval::decode(VariableLengthData const& encodedValue)
   {
      _impl->value = static_cast<Integer64>(microrti::internal::decodeTime(encodedValue));
   }

   void HLAinteger64Interval::decode(void const* buffer, size_t bufferSize)
   {
      _impl->value = static_cast<Integer64>(microrti::internal::decodeTime(buffer, bufferSize));
   }

   std::wstring HLAinteger64Interval::toString() const
   {
      return std::to_wstring(_impl->value);
   }

   std::wstring HLAinteger64Interval::implementationName() const
   {
      return L"HLAinteger64Time";
   }

   Integer64 HLAinteger64Interval::getInterval() const
   {
      return _impl->value;
   }

   void HLAinteger64Interval::setInterval(Integer64 value)
   {
      _impl->value = value;
   }

   HLAinteger64Interval::operator Integer64() const
   {
      return _impl->value;
   }
}
