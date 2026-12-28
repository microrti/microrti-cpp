// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include <RTI/time/HLAfloat64Interval.h>
#include <RTI/time/HLAfloat64Time.h>
#include <RTI/time/HLAfloat64TimeFactory.h>

namespace rti1516_2025
{
   HLAfloat64TimeFactory::HLAfloat64TimeFactory() = default;

   HLAfloat64TimeFactory::~HLAfloat64TimeFactory() noexcept = default;

   std::unique_ptr<HLAfloat64Time> HLAfloat64TimeFactory::makeLogicalTime(double value)
   {
      return std::unique_ptr<HLAfloat64Time>(new HLAfloat64Time(value));
   }

   std::unique_ptr<LogicalTime> HLAfloat64TimeFactory::makeInitial()
   {
      std::unique_ptr<LogicalTime> time(new HLAfloat64Time());
      time->setInitial();
      return time;
   }

   std::unique_ptr<LogicalTime> HLAfloat64TimeFactory::makeFinal()
   {
      std::unique_ptr<LogicalTime> time(new HLAfloat64Time());
      time->setFinal();
      return time;
   }

   std::unique_ptr<HLAfloat64Interval> HLAfloat64TimeFactory::makeLogicalTimeInterval(double value)
   {
      return std::unique_ptr<HLAfloat64Interval>(new HLAfloat64Interval(value));
   }

   std::unique_ptr<LogicalTimeInterval> HLAfloat64TimeFactory::makeZero()
   {
      std::unique_ptr<LogicalTimeInterval> interval(new HLAfloat64Interval());
      interval->setZero();
      return interval;
   }

   std::unique_ptr<LogicalTimeInterval> HLAfloat64TimeFactory::makeEpsilon()
   {
      std::unique_ptr<LogicalTimeInterval> interval(new HLAfloat64Interval());
      interval->setEpsilon();
      return interval;
   }

   std::unique_ptr<LogicalTime> HLAfloat64TimeFactory::decodeLogicalTime(
      VariableLengthData const& encodedLogicalTime)
   {
      std::unique_ptr<LogicalTime> time(new HLAfloat64Time());
      time->decode(encodedLogicalTime);
      return time;
   }

   std::unique_ptr<LogicalTime> HLAfloat64TimeFactory::decodeLogicalTime(void const* buffer, size_t bufferSize)
   {
      std::unique_ptr<LogicalTime> time(new HLAfloat64Time());
      time->decode(buffer, bufferSize);
      return time;
   }

   std::unique_ptr<LogicalTimeInterval> HLAfloat64TimeFactory::decodeLogicalTimeInterval(
      VariableLengthData const& encodedValue)
   {
      std::unique_ptr<LogicalTimeInterval> interval(new HLAfloat64Interval());
      interval->decode(encodedValue);
      return interval;
   }

   std::unique_ptr<LogicalTimeInterval> HLAfloat64TimeFactory::decodeLogicalTimeInterval(
      void const* buffer, size_t bufferSize)
   {
      std::unique_ptr<LogicalTimeInterval> interval(new HLAfloat64Interval());
      interval->decode(buffer, bufferSize);
      return interval;
   }

   std::wstring HLAfloat64TimeFactory::getName() const
   {
      return L"HLAfloat64Time";
   }
}
