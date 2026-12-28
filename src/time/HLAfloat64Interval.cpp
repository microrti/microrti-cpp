// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include <cmath>
#include <limits>

#include <RTI/time/HLAfloat64Interval.h>
#include <RTI/time/HLAfloat64Time.h>

#include "time/arithmetic.h"
#include "time/octets.h"

namespace rti1516_2025
{
   class HLAfloat64IntervalImpl
   {
   public:
      explicit HLAfloat64IntervalImpl(double initial) : value(initial) {}

      double value;
   };

   namespace
   {
      double const ZERO = 0.0;
      double const EPSILON = std::numeric_limits<double>::denorm_min();

      // See HLAfloat64Time.
      double notNan(double value)
      {
         if (std::isnan(value)) {
            throw InvalidLogicalTimeInterval(L"a logical time interval cannot be NaN");
         }
         return value;
      }

      HLAfloat64Interval const& sameType(LogicalTimeInterval const& interval)
      {
         HLAfloat64Interval const* const same = dynamic_cast<HLAfloat64Interval const*>(&interval);
         if (same == nullptr) {
            throw InvalidLogicalTimeInterval(
               L"not an interval of HLAfloat64Time but of " + interval.implementationName());
         }
         return *same;
      }

      double valueOf(LogicalTime const& time)
      {
         HLAfloat64Time const* const same = dynamic_cast<HLAfloat64Time const*>(&time);
         if (same == nullptr) {
            throw InvalidLogicalTime(L"not an HLAfloat64Time but an " + time.implementationName());
         }
         return same->getTime();
      }
   }

   HLAfloat64Interval::HLAfloat64Interval() : _impl(new HLAfloat64IntervalImpl(ZERO)) {}

   HLAfloat64Interval::HLAfloat64Interval(HLAfloat64Interval const& rhs)
      : LogicalTimeInterval(rhs), _impl(new HLAfloat64IntervalImpl(rhs._impl->value))
   {
   }

   HLAfloat64Interval::HLAfloat64Interval(LogicalTimeInterval const& rhs)
      : _impl(new HLAfloat64IntervalImpl(sameType(rhs)._impl->value))
   {
   }

   HLAfloat64Interval::HLAfloat64Interval(double value) : _impl(new HLAfloat64IntervalImpl(notNan(value))) {}

   HLAfloat64Interval::~HLAfloat64Interval() noexcept
   {
      delete _impl;
   }

   void HLAfloat64Interval::setZero()
   {
      _impl->value = ZERO;
   }

   bool HLAfloat64Interval::isZero() const
   {
      return _impl->value == ZERO;
   }

   void HLAfloat64Interval::setEpsilon()
   {
      _impl->value = EPSILON;
   }

   bool HLAfloat64Interval::isEpsilon() const
   {
      return _impl->value == EPSILON;
   }

   HLAfloat64Interval& HLAfloat64Interval::operator=(LogicalTimeInterval const& value)
   {
      _impl->value = sameType(value)._impl->value;
      return *this;
   }

   HLAfloat64Interval& HLAfloat64Interval::operator=(HLAfloat64Interval const& value)
   {
      _impl->value = value._impl->value;
      return *this;
   }

   // The rounded sum, even when that is the interval unchanged. 12.4.2 forces a change on times; the C++ API
   // asks nothing of intervals, where the Java API does (Annex B). As in the Rust client.
   LogicalTimeInterval& HLAfloat64Interval::operator+=(LogicalTimeInterval const& addend)
   {
      _impl->value = microrti::internal::add(_impl->value, sameType(addend)._impl->value);
      return *this;
   }

   LogicalTimeInterval& HLAfloat64Interval::operator-=(LogicalTimeInterval const& subtrahend)
   {
      _impl->value = microrti::internal::subtract(_impl->value, sameType(subtrahend)._impl->value);
      return *this;
   }

   bool HLAfloat64Interval::operator>(LogicalTimeInterval const& value) const
   {
      return _impl->value > sameType(value)._impl->value;
   }

   bool HLAfloat64Interval::operator<(LogicalTimeInterval const& value) const
   {
      return _impl->value < sameType(value)._impl->value;
   }

   bool HLAfloat64Interval::operator==(LogicalTimeInterval const& value) const
   {
      return _impl->value == sameType(value)._impl->value;
   }

   bool HLAfloat64Interval::operator>=(LogicalTimeInterval const& value) const
   {
      return _impl->value >= sameType(value)._impl->value;
   }

   bool HLAfloat64Interval::operator<=(LogicalTimeInterval const& value) const
   {
      return _impl->value <= sameType(value)._impl->value;
   }

   // Signed, as for HLAinteger64Interval.
   void HLAfloat64Interval::setToDifference(LogicalTime const& minuend, LogicalTime const& subtrahend)
   {
      _impl->value = microrti::internal::subtract(valueOf(minuend), valueOf(subtrahend));
   }

   VariableLengthData HLAfloat64Interval::encode() const
   {
      return microrti::internal::encodeTime(microrti::internal::toBits(_impl->value));
   }

   size_t HLAfloat64Interval::encode(void* buffer, size_t bufferSize) const
   {
      return microrti::internal::encodeTime(microrti::internal::toBits(_impl->value), buffer, bufferSize);
   }

   size_t HLAfloat64Interval::encodedLength() const
   {
      return microrti::internal::TIME_LENGTH;
   }

   void HLAfloat64Interval::decode(VariableLengthData const& encodedValue)
   {
      _impl->value = microrti::internal::fromBits(microrti::internal::decodeTime(encodedValue));
   }

   void HLAfloat64Interval::decode(void const* buffer, size_t bufferSize)
   {
      _impl->value = microrti::internal::fromBits(microrti::internal::decodeTime(buffer, bufferSize));
   }

   std::wstring HLAfloat64Interval::toString() const
   {
      return microrti::internal::toText(_impl->value);
   }

   std::wstring HLAfloat64Interval::implementationName() const
   {
      return L"HLAfloat64Time";
   }

   double HLAfloat64Interval::getInterval() const
   {
      return _impl->value;
   }

   void HLAfloat64Interval::setInterval(double value)
   {
      _impl->value = notNan(value);
   }

   HLAfloat64Interval::operator double() const
   {
      return _impl->value;
   }
}
