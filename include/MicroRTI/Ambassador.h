// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// What this library adds to the RTI ambassadors of the standard API. The functions that take an RTI ambassador take
// one made by this library, and throw std::invalid_argument for one of another RTI. A program or a shared object linked
// to the static libraries has a library of its own: it gives them the RTI ambassadors it has made itself. The README
// tells under "Limits" what becomes of one that was made in another place.
#pragma once

#include <functional>
#include <string>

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
   // not wait in such a circle either, and the evoke functions return false at once. This is what happens when an
   // RTI vanishes and the Connection Lost of each federate destroys the ambassador of the other.
   RTI_EXPORT void closeConnection(rti1516_2025::RTIambassador& ambassador);

   // Whether the ambassador is connected to an RTI. Also notices a fault of the connection, which the federate
   // ambassador is then told with Connection Lost.
   RTI_EXPORT bool isConnected(rti1516_2025::RTIambassador const& ambassador);

   // An exception that left a callback of a federate ambassador, or a callback that could not be delivered.
   struct CallbackFailure
   {
      // The function of the federate ambassador, such as L"receiveInteraction".
      std::wstring callback;
      // The name() of an exception of the standard API, such as L"ObjectInstanceNotKnown"; L"std::exception" for
      // one of the C++ library or derived from it; empty for a value that is neither. L"RTIinternalError" too for
      // a callback this library could not read, which the federate ambassador did not receive.
      std::wstring exception;
      // Its what(); empty for such a value.
      std::wstring text;
   };

   typedef std::function<void(CallbackFailure const& failure)> CallbackFailureHandler;

   // Has a function called with every exception that leaves a callback, for all the RTI ambassadors of this library.
   // Without one, the library writes a line on the standard error stream. A function that does nothing silences it;
   // an empty CallbackFailureHandler brings the line back.
   //
   // In any case the RTI is told, with a FederateInternalError, and the next callbacks are delivered. The function
   // is called on the thread of the callback, once that one has left the federate ambassador, and may invoke what a
   // callback may (12.8). Connections with threads of their own may call it at the same time, and may still be in
   // the old function when this one returns. What it throws is ignored.
   RTI_EXPORT void setCallbackFailureHandler(CallbackFailureHandler const& handler);
}
