// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The authorization library (12.12.1.1): it forwards every name to the RTI library. A federation with
// authorizers of its own builds its own library of this name.

#include <RTI/auth/AuthorizerFactory.h>
#include <RTI/auth/HLAauthorizerFactoryFactory.h>
#include <RTI/libauth/AuthorizerFactoryFactory.h>

namespace rti1516_2025
{
   std::unique_ptr<AuthorizerFactory> AuthorizerFactoryFactory::getAuthorizerFactory(
      std::wstring const& authorizerName)
   {
      return HLAauthorizerFactoryFactory::getAuthorizerFactory(authorizerName);
   }
}
