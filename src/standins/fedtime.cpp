// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// Stand-in of the logical time library, which the RTI library is linked against (src/CMakeLists.txt). It is
// never installed and never runs.

#include <RTI/libfedtime/LogicalTimeFactoryFactory.h>

#include <cstdlib>

namespace rti1516_2025
{
   std::unique_ptr<LogicalTimeFactory> LogicalTimeFactoryFactory::makeLogicalTimeFactory(std::wstring const&)
   {
      std::abort();
   }
}
