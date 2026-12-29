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

#ifdef _WIN32
      // True once Windows has ended the other threads of the process, before it destroys the static objects of the
      // DLLs. A mutex one of them held is never given back: nothing may be taken or waited for any more.
      bool threadsAreGone();
#endif
   }
}
