// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include <RTI/time/HLAinteger64Interval.h>
#include <RTI/time/HLAinteger64Time.h>
#include <RTI/time/HLAinteger64TimeFactory.h>

namespace rti1516_2025
{
   HLAinteger64TimeFactory::HLAinteger64TimeFactory() = default;

   HLAinteger64TimeFactory::~HLAinteger64TimeFactory() noexcept = default;

   std::unique_ptr<HLAinteger64Time> HLAinteger64TimeFactory::makeLogicalTime(Integer64 value)
   {
      return std::unique_ptr<HLAinteger64Time>(new HLAinteger64Time(value));
   }

   std::unique_ptr<LogicalTime> HLAinteger64TimeFactory::makeInitial()
   {
      std::unique_ptr<LogicalTime> time(new HLAinteger64Time());
      time->setInitial();
      return time;
   }

   std::unique_ptr<LogicalTime> HLAinteger64TimeFactory::makeFinal()
   {
      std::unique_ptr<LogicalTime> time(new HLAinteger64Time());
      time->setFinal();
      return time;
   }

   std::unique_ptr<HLAinteger64Interval> HLAinteger64TimeFactory::makeLogicalTimeInterval(Integer64 value)
   {
      return std::unique_ptr<HLAinteger64Interval>(new HLAinteger64Interval(value));
   }

   std::unique_ptr<LogicalTimeInterval> HLAinteger64TimeFactory::makeZero()
   {
      std::unique_ptr<LogicalTimeInterval> interval(new HLAinteger64Interval());
      interval->setZero();
      return interval;
   }

   std::unique_ptr<LogicalTimeInterval> HLAinteger64TimeFactory::makeEpsilon()
   {
      std::unique_ptr<LogicalTimeInterval> interval(new HLAinteger64Interval());
      interval->setEpsilon();
      return interval;
   }

   std::unique_ptr<LogicalTime> HLAinteger64TimeFactory::decodeLogicalTime(
      VariableLengthData const& encodedLogicalTime)
   {
      std::unique_ptr<LogicalTime> time(new HLAinteger64Time());
      time->decode(encodedLogicalTime);
      return time;
   }

   std::unique_ptr<LogicalTime> HLAinteger64TimeFactory::decodeLogicalTime(void const* buffer, size_t bufferSize)
   {
      std::unique_ptr<LogicalTime> time(new HLAinteger64Time());
      time->decode(buffer, bufferSize);
      return time;
   }

   std::unique_ptr<LogicalTimeInterval> HLAinteger64TimeFactory::decodeLogicalTimeInterval(
      VariableLengthData const& encodedValue)
   {
      std::unique_ptr<LogicalTimeInterval> interval(new HLAinteger64Interval());
      interval->decode(encodedValue);
      return interval;
   }

   std::unique_ptr<LogicalTimeInterval> HLAinteger64TimeFactory::decodeLogicalTimeInterval(
      void const* buffer, size_t bufferSize)
   {
      std::unique_ptr<LogicalTimeInterval> interval(new HLAinteger64Interval());
      interval->decode(buffer, bufferSize);
      return interval;
   }

   std::wstring HLAinteger64TimeFactory::getName() const
   {
      return L"HLAinteger64Time";
   }
}
