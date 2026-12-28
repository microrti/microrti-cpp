// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// What the abstract classes of the logical times leave to the library, and the choice of a standard factory.

#include <ostream>

#include <RTI/time/HLAfloat64TimeFactory.h>
#include <RTI/time/HLAinteger64TimeFactory.h>
#include <RTI/time/HLAlogicalTimeFactoryFactory.h>
#include <RTI/time/LogicalTime.h>
#include <RTI/time/LogicalTimeFactory.h>
#include <RTI/time/LogicalTimeInterval.h>

namespace rti1516_2025
{
   std::wostream& operator<<(std::wostream& stream, LogicalTime const& time)
   {
      return stream << time.toString();
   }

   std::wostream& operator<<(std::wostream& stream, LogicalTimeInterval const& interval)
   {
      return stream << interval.toString();
   }

   LogicalTimeFactory::~LogicalTimeFactory() noexcept = default;

   // Literals, not the constants of the headers: a static object of the federate may ask before those of this
   // library are made. The empty name is the default of 4.5, HLAfloat64Time.
   std::unique_ptr<LogicalTimeFactory> HLAlogicalTimeFactoryFactory::makeLogicalTimeFactory(
      std::wstring const& implementationName)
   {
      std::unique_ptr<LogicalTimeFactory> factory;
      if (implementationName.empty() || implementationName == L"HLAfloat64Time") {
         factory.reset(new HLAfloat64TimeFactory());
      } else if (implementationName == L"HLAinteger64Time") {
         factory.reset(new HLAinteger64TimeFactory());
      }
      return factory;
   }
}
