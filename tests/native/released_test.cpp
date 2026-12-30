// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The library of the last release on this core, as a process of Windows may put them together: this file knows only
// the header of that release.

#include <doctest.h>

#include "released/microrti_core.h"

#include <cstdint>
#include <string>

namespace
{
   mrti_bytes const nothing{nullptr, 0};

   struct Released
   {
      int callbacks = 0;
      int releases = 0;

      static void deliver(void* context, mrti_bytes const*, size_t, mrti_bytes, mrti_buffer*)
      {
         ++static_cast<Released*>(context)->callbacks;
      }
      static void release(void* context)
      {
         ++static_cast<Released*>(context)->releases;
      }
   };

   std::string taken(mrti_buffer& buffer)
   {
      std::string const text(reinterpret_cast<char const*>(buffer.data), buffer.length);
      mrti_buffer_free(&buffer);
      return text;
   }

   std::string const refusal = "RTIinternalError\nthe core of the library is of another version: interface ";
}

TEST_CASE("a library of the interface 2 or 3 makes its objects, and its Connect fails")
{
   int64_t rti = 0;
   REQUIRE(mrti_embedded_new(nothing, 0, &rti, nullptr) == MRTI_OK);
   int64_t ambassador = 0;
   SUBCASE("on its own RTI")
   {
      REQUIRE(mrti_ambassador_new_embedded(rti, &ambassador, nullptr) == MRTI_OK);
   }
   SUBCASE("on an address")
   {
      REQUIRE(mrti_ambassador_new(&ambassador, nullptr) == MRTI_OK);
   }
   SUBCASE("with a number that is not in use")
   {
      ambassador = -1;
   }
   for (int32_t const model : {MRTI_IMMEDIATE, MRTI_EVOKED}) {
      CAPTURE(model);
      Released receiver;
      mrti_buffer result{nullptr, 0, 0};
      mrti_buffer failure{nullptr, 0, 0};
      CHECK(mrti_connect(ambassador, model, &Released::deliver, &Released::release, &receiver, nothing, nothing,
                         &result, &failure)
            == MRTI_FAILED);
      CHECK(taken(failure).find(refusal) == 0);
      CHECK(result.data == nullptr);
      // As the contract says, also of a Connect that fails: the library deletes the context there.
      CHECK(receiver.releases == 1);
      CHECK(receiver.callbacks == 0);
      // Without what may be null.
      CHECK(mrti_connect(ambassador, model, nullptr, nullptr, nullptr, nothing, nothing, nullptr, nullptr)
            == MRTI_FAILED);
   }
   if (ambassador != -1) {
      int32_t state = -1;
      CHECK(mrti_state(ambassador, &state, nullptr) == MRTI_OK);
      CHECK(state == 0);
      // Every service answers, as for an ambassador that is not connected.
      mrti_buffer failure{nullptr, 0, 0};
      CHECK(mrti_resign(ambassador, 0, &failure) == MRTI_FAILED);
      CHECK(taken(failure).find("NotConnected") == 0);
   }
   mrti_ambassador_free(ambassador);
   mrti_embedded_free(rti);
}
