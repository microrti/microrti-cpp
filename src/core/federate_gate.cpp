// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "core/federate_gate.h"

#include <iterator>
#include <map>

namespace microrti
{
   namespace internal
   {
      namespace
      {
         // The gate the thread is through: that of the callback it is delivering. The callback keeps it alive.
         thread_local FederateGate* through = nullptr;

         struct Gates
         {
            std::mutex mutex;
            std::map<rti1516_2025::FederateAmbassador const*, std::weak_ptr<FederateGate>> byFederate;
         };

         // Never destroyed: a static RTI ambassador of the federate may outlive any object of this file.
         Gates& gates()
         {
            static Gates& gates = *new Gates();
            return gates;
         }
      }

      std::shared_ptr<FederateGate> FederateGate::of(rti1516_2025::FederateAmbassador const* federate)
      {
         Gates& all = gates();
         std::lock_guard<std::mutex> const lock(all.mutex);
         for (auto entry = all.byFederate.begin(); entry != all.byFederate.end();) {
            entry = entry->second.expired() ? all.byFederate.erase(entry) : std::next(entry);
         }
         std::weak_ptr<FederateGate>& known = all.byFederate[federate];
         std::shared_ptr<FederateGate> gate = known.lock();
         if (!gate) {
            gate = std::make_shared<FederateGate>();
            known = gate;
         }
         return gate;
      }

      void FederateGate::enter()
      {
         std::unique_lock<std::mutex> lock(_mutex);
         std::uint64_t const turn = _next++;
         _changed.wait(lock, [&] { return _served == turn; });
         through = this;
      }

      void FederateGate::leave()
      {
         {
            std::lock_guard<std::mutex> const lock(_mutex);
            ++_served;
            // Under the lock: whoever comes next may be the last user of this object.
            _changed.notify_all();
         }
         through = nullptr;
      }

      std::uint64_t FederateGate::arrivals() const
      {
         std::lock_guard<std::mutex> const lock(_mutex);
         return _next;
      }

      GateLeave::GateLeave(bool leave) : _gate(leave ? through : nullptr)
      {
         if (_gate != nullptr) {
            _gate->leave();
         }
      }

      GateLeave::~GateLeave()
      {
         if (_gate != nullptr) {
            _gate->enter();
         }
      }
   }
}
