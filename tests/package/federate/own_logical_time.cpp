// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The logical time library of a federation, in the place of the one of MicroRTI (12.12.1.1). It says when the RTI
// library calls it, and has the standard logical times of the RTI library.

#include <RTI/libfedtime/LogicalTimeFactoryFactory.h>
#include <RTI/time/HLAlogicalTimeFactoryFactory.h>

#include <cstdio>
#include <string>

namespace rti1516_2025
{
   std::unique_ptr<LogicalTimeFactory> LogicalTimeFactoryFactory::makeLogicalTimeFactory(
      std::wstring const& implementationName)
   {
      std::string const name(implementationName.begin(), implementationName.end());
      std::printf("own logical time library: %s\n", name.c_str());
      std::fflush(stdout);
      return HLAlogicalTimeFactoryFactory::makeLogicalTimeFactory(implementationName);
   }
}
