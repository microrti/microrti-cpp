// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The connections still open when the process ends.
#pragma once

namespace microrti
{
   namespace internal
   {
      // Has the connections to RTIs on the network closed at the end of the process, once the static objects
      // of the federate are destroyed. Called before the first connection; once is enough.
      void closeConnectionsAtExit();
   }
}
