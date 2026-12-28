// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// Lets one thread at a time into a federate ambassador, whatever the number of RTI ambassadors it was given
// to (12.8). There is one gate per address of a federate ambassador in use.
//
// The callbacks of one connection never overlap anyway, so a gate only makes a thread wait when several
// connections share the instance. That wait never closes a circle inside the library: a thread at a gate
// holds no gate, and one that is through never waits for a callback. The operations that wait for a callback
// of another connection (Connect, Disconnect, the end of an ambassador, the two Evoke services, Disable
// Callbacks) leave the gate while they last when a callback invokes them (GateLeave), as a condition variable
// leaves its mutex. No other service waits for a callback.
#pragma once

#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>

namespace rti1516_2025
{
   class FederateAmbassador;
}

namespace microrti
{
   namespace internal
   {
      class FederateGate
      {
      public:
         // The gate of this federate ambassador, shared by the connections that use it.
         static std::shared_ptr<FederateGate> of(rti1516_2025::FederateAmbassador const* federate);

         // Waits until no other thread is in the federate ambassador, first come first served.
         void enter();
         void leave();
         // How many times a thread has come to enter, those that wait included. For the tests.
         std::uint64_t arrivals() const;

      private:
         mutable std::mutex _mutex;
         std::condition_variable _changed;
         std::uint64_t _next = 0;
         std::uint64_t _served = 0;
      };

      // Through the gate for the life of this object.
      class GatePass
      {
      public:
         explicit GatePass(FederateGate& gate) : _gate(gate)
         {
            _gate.enter();
         }
         ~GatePass()
         {
            _gate.leave();
         }
         GatePass(GatePass const&) = delete;
         GatePass& operator=(GatePass const&) = delete;

      private:
         FederateGate& _gate;
      };

      // Out of the gate the thread is through, if any, for the life of this object. With `leave` false it does
      // nothing: the thread stays where it is.
      class GateLeave
      {
      public:
         explicit GateLeave(bool leave = true);
         ~GateLeave();
         GateLeave(GateLeave const&) = delete;
         GateLeave& operator=(GateLeave const&) = delete;

      private:
         FederateGate* const _gate;
      };
   }
}
