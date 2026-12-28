// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// Stand-in of the authorization library, which the RTI library is linked against (src/CMakeLists.txt). It is
// never installed and never runs.

#include <RTI/auth/AuthorizerFactory.h>
#include <RTI/libauth/AuthorizerFactoryFactory.h>

#include <cstdlib>

namespace rti1516_2025
{
   std::unique_ptr<AuthorizerFactory> AuthorizerFactoryFactory::getAuthorizerFactory(std::wstring const&)
   {
      std::abort();
   }
}
