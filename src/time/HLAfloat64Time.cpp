// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include <cmath>
#include <limits>

#include <RTI/time/HLAfloat64Time.h>

#include "time/arithmetic.h"
#include "time/octets.h"

namespace rti1516_2025
{
   class HLAfloat64TimeImpl
   {
   public:
      explicit HLAfloat64TimeImpl(double initial) : value(initial) {}

      double value;
   };

   namespace
   {
      double const INITIAL = 0.0;
      double const FINAL = std::numeric_limits<double>::max();

      // A NaN is no value: it has no place in the order of the times. Infinite and negative values are left
      // to the RTI.
      double notNan(double value)
      {
         if (std::isnan(value)) {
            throw InvalidLogicalTime(L"a logical time cannot be NaN");
         }
         return value;
      }

      HLAfloat64Time const& sameType(LogicalTime const& time)
      {
         HLAfloat64Time const* const same = dynamic_cast<HLAfloat64Time const*>(&time);
         if (same == nullptr) {
            throw InvalidLogicalTime(L"not an HLAfloat64Time but an " + time.implementationName());
         }
         return *same;
      }

      double valueOf(LogicalTimeInterval const& interval)
      {
         HLAfloat64Interval const* const same = dynamic_cast<HLAfloat64Interval const*>(&interval);
         if (same == nullptr) {
            throw InvalidLogicalTimeInterval(
               L"not an interval of HLAfloat64Time but of " + interval.implementationName());
         }
         return same->getInterval();
      }
   }

   HLAfloat64Time::HLAfloat64Time() : _impl(new HLAfloat64TimeImpl(INITIAL)) {}

   HLAfloat64Time::HLAfloat64Time(double const& value) : _impl(new HLAfloat64TimeImpl(notNan(value))) {}

   HLAfloat64Time::HLAfloat64Time(LogicalTime const& value)
      : _impl(new HLAfloat64TimeImpl(sameType(value)._impl->value))
   {
   }

   HLAfloat64Time::HLAfloat64Time(HLAfloat64Time const& value)
      : LogicalTime(value), _impl(new HLAfloat64TimeImpl(value._impl->value))
   {
   }

   HLAfloat64Time::~HLAfloat64Time() noexcept
   {
      delete _impl;
   }

   void HLAfloat64Time::setInitial()
   {
      _impl->value = INITIAL;
   }

   bool HLAfloat64Time::isInitial() const
   {
      return _impl->value == INITIAL;
   }

   void HLAfloat64Time::setFinal()
   {
      _impl->value = FINAL;
   }

   bool HLAfloat64Time::isFinal() const
   {
      return _impl->value == FINAL;
   }

   HLAfloat64Time& HLAfloat64Time::operator=(LogicalTime const& value)
   {
      _impl->value = sameType(value)._impl->value;
      return *this;
   }

   HLAfloat64Time& HLAfloat64Time::operator=(HLAfloat64Time const& value)
   {
      _impl->value = value._impl->value;
      return *this;
   }

   LogicalTime& HLAfloat64Time::operator+=(LogicalTimeInterval const& addend)
   {
      _impl->value = microrti::internal::moveForward(_impl->value, valueOf(addend));
      return *this;
   }

   LogicalTime& HLAfloat64Time::operator-=(LogicalTimeInterval const& subtrahend)
   {
      _impl->value = microrti::internal::moveBack(_impl->value, valueOf(subtrahend));
      return *this;
   }

   bool HLAfloat64Time::operator>(LogicalTime const& value) const
   {
      return _impl->value > sameType(value)._impl->value;
   }

   bool HLAfloat64Time::operator<(LogicalTime const& value) const
   {
      return _impl->value < sameType(value)._impl->value;
   }

   bool HLAfloat64Time::operator==(LogicalTime const& value) const
   {
      return _impl->value == sameType(value)._impl->value;
   }

   bool HLAfloat64Time::operator>=(LogicalTime const& value) const
   {
      return _impl->value >= sameType(value)._impl->value;
   }

   bool HLAfloat64Time::operator<=(LogicalTime const& value) const
   {
      return _impl->value <= sameType(value)._impl->value;
   }

   VariableLengthData HLAfloat64Time::encode() const
   {
      return microrti::internal::encodeTime(microrti::internal::toBits(_impl->value));
   }

   size_t HLAfloat64Time::encode(void* buffer, size_t bufferSize) const
   {
      return microrti::internal::encodeTime(microrti::internal::toBits(_impl->value), buffer, bufferSize);
   }

   size_t HLAfloat64Time::encodedLength() const
   {
      return microrti::internal::TIME_LENGTH;
   }

   void HLAfloat64Time::decode(VariableLengthData const& encodedLogicalTime)
   {
      _impl->value = microrti::internal::fromBits(microrti::internal::decodeTime(encodedLogicalTime));
   }

   void HLAfloat64Time::decode(void const* buffer, size_t bufferSize)
   {
      _impl->value = microrti::internal::fromBits(microrti::internal::decodeTime(buffer, bufferSize));
   }

   std::wstring HLAfloat64Time::toString() const
   {
      return microrti::internal::toText(_impl->value);
   }

   std::wstring HLAfloat64Time::implementationName() const
   {
      return L"HLAfloat64Time";
   }

   double HLAfloat64Time::getTime() const
   {
      return _impl->value;
   }

   void HLAfloat64Time::setTime(double value)
   {
      _impl->value = notNan(value);
   }

   HLAfloat64Time::operator double() const
   {
      return _impl->value;
   }
}
