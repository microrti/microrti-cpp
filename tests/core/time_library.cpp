// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// A logical time library (12.12.1.1) as a federation may bring its own: that of this project, and three names that
// make it fail.

#include <stdexcept>

#include <RTI/Exception.h>
#include <RTI/libfedtime/LogicalTimeFactoryFactory.h>
#include <RTI/time/HLAlogicalTimeFactoryFactory.h>

namespace rti1516_2025
{
   std::unique_ptr<LogicalTimeFactory> LogicalTimeFactoryFactory::makeLogicalTimeFactory(
      std::wstring const& implementationName)
   {
      if (implementationName == L"ThrowsOfTheApi") {
         throw InvalidLogicalTime(L"of the API");
      }
      if (implementationName == L"ThrowsStandard") {
         throw std::runtime_error("standard");
      }
      if (implementationName == L"ThrowsNumber") {
         throw 5;
      }
      return HLAlogicalTimeFactoryFactory::makeLogicalTimeFactory(implementationName);
   }
}
