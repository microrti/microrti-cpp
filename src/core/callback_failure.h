// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// What the federate ambassador threw, told on this side: the RTI is told too, but may show it to nobody.
#pragma once

#include <MicroRTI/Ambassador.h>

namespace microrti
{
   namespace internal
   {
      // Gives the failure to the function of the federate, or writes a line on the standard error stream without
      // one. Whatever that function throws ends here.
      void tellCallbackFailure(CallbackFailure const& failure) noexcept;
   }
}
