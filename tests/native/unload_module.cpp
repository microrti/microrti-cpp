// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// A library that holds the core, as the RTI library does, for unload_program.

#include "core.h"

// Leaves an ambassador with callbacks under way and an RTI that ticks. Returns how many callbacks came.
extern "C" __attribute__((visibility("default"))) unsigned long use_the_core(void)
{
   static core::Receiver& receiver = *new core::Receiver;
   core::Buffer failure;
   int64_t embedded = 0;
   int64_t ambassador = 0;
   mrti_embedded_new(core::nothing, 0.001, &embedded, failure);
   mrti_ambassador_new_embedded(embedded, &ambassador, failure);
   core::Rti rti(ambassador);
   if (failure.given() || !rti.connect(MRTI_IMMEDIATE, receiver).empty()) {
      return 0;
   }
   for (int i = 0; i < 1000; ++i) {
      rti.call(core::listFederationExecutions);
   }
   receiver.waitFor(1);
   return static_cast<unsigned long>(receiver.count());
}
