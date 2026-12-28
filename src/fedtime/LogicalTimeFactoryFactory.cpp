// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The logical time library (12.12.1.1): it forwards every name to the RTI library. A federation with logical
// time classes of its own builds its own library of this name.

#include <RTI/libfedtime/LogicalTimeFactoryFactory.h>
#include <RTI/time/HLAlogicalTimeFactoryFactory.h>

namespace rti1516_2025
{
   std::unique_ptr<LogicalTimeFactory> LogicalTimeFactoryFactory::makeLogicalTimeFactory(
      std::wstring const& implementationName)
   {
      return HLAlogicalTimeFactoryFactory::makeLogicalTimeFactory(implementationName);
   }
}
