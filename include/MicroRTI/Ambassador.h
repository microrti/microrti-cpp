// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// What this library adds to the RTI ambassadors of the standard API. Both functions take an RTI ambassador made by
// this library, and throw std::invalid_argument for any other.
#pragma once

#include <RTI/RTIambassador.h>
#include <RTI/SpecificConfig.h>

namespace microrti
{
   // Ends the connection without the Disconnect service, whatever the state of the federate.
   //
   // The RTI sees the connection end as it would see it lost: a federate still joined is resigned by the RTI with
   // its Automatic Resign Directive (4.1.6, 4.12). The federate ambassador does not receive Connection Lost. Does
   // nothing when the ambassador is not connected. Unlike Disconnect it may be called within a callback of this
   // ambassador: no other callback is delivered then. Elsewhere it waits for the callback in progress, and for a
   // Connect or a Disconnect of another thread. The ambassador may connect again afterwards.
   //
   // The destructor of an RTI ambassador does the same.
   //
   // When callbacks in progress on several threads each end the connection of another one's ambassador (with this
   // function, the destructor or Disconnect) and would wait for each other in a circle, the last to call does not
   // wait. The connection is over when the call returns and no other callback is delivered, but the callback in
   // progress goes on: its federate ambassador must live until that callback has returned. Disable Callbacks does
   // not wait in such a circle either. This is what happens when an RTI vanishes and the Connection Lost of each
   // federate destroys the ambassador of the other.
   RTI_EXPORT void closeConnection(rti1516_2025::RTIambassador& ambassador);

   // Whether the ambassador is connected to an RTI. Also notices a fault of the connection, which the federate
   // ambassador is then told with Connection Lost.
   RTI_EXPORT bool isConnected(rti1516_2025::RTIambassador const& ambassador);
}
