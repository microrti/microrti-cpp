// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The library with the core of another version, as a process of Windows may give it: this file is the core. Its
// functions are those the library calls; they do nothing and tell their names.

#include <doctest.h>

#include <RTI/RTI1516.h>

#include <MicroRTI/EmbeddedRti.h>

#include <functional>
#include <string>
#include <vector>

#include <microrti_core.h>

#include "foundation/text.h"

using microrti::EmbeddedRti;

namespace
{
   std::uint32_t version = MRTI_ABI_VERSION;
   std::vector<std::string> called;

   std::int32_t refused(char const* function)
   {
      called.push_back(function);
      return MRTI_FAILED;
   }
}

extern "C"
{
   uint32_t mrti_abi_version(void)
   {
      return version;
   }

   // What the beginning and the end of a process call, whatever the version.
   void mrti_end_connections(double) {}
#ifdef _WIN32
   int32_t mrti_stay(double, mrti_at_exit)
   {
      return 0;
   }
#endif

   // A buffer nothing was put into.
   void mrti_buffer_free(mrti_buffer*) {}

   void mrti_buffer_set(mrti_buffer*, mrti_bytes)
   {
      called.push_back("mrti_buffer_set");
   }
   int32_t mrti_core_version(mrti_buffer*, mrti_buffer*)
   {
      return refused("mrti_core_version");
   }
   int32_t mrti_ambassador_new(int64_t*, mrti_buffer*)
   {
      return refused("mrti_ambassador_new");
   }
   int32_t mrti_ambassador_new_embedded(int64_t, int64_t*, mrti_buffer*)
   {
      return refused("mrti_ambassador_new_embedded");
   }
   void mrti_ambassador_free(int64_t)
   {
      called.push_back("mrti_ambassador_free");
   }
   int32_t mrti_connect_receiver(int64_t, int32_t, mrti_receiver const*, mrti_bytes, mrti_bytes, mrti_buffer*,
                                 mrti_buffer*)
   {
      return refused("mrti_connect_receiver");
   }
   int32_t mrti_disconnect(int64_t, mrti_buffer*)
   {
      return refused("mrti_disconnect");
   }
   int32_t mrti_close(int64_t, mrti_buffer*)
   {
      return refused("mrti_close");
   }
   int32_t mrti_join(int64_t, mrti_bytes, mrti_bytes, mrti_bytes, mrti_bytes, mrti_buffer*, mrti_buffer*)
   {
      return refused("mrti_join");
   }
   int32_t mrti_resign(int64_t, int32_t, mrti_buffer*)
   {
      return refused("mrti_resign");
   }
   int32_t mrti_evoke_callback(int64_t, double, int32_t*, mrti_buffer*)
   {
      return refused("mrti_evoke_callback");
   }
   int32_t mrti_evoke_multiple_callbacks(int64_t, double, double, int32_t*, mrti_buffer*)
   {
      return refused("mrti_evoke_multiple_callbacks");
   }
   int32_t mrti_enable_callbacks(int64_t, mrti_buffer*)
   {
      return refused("mrti_enable_callbacks");
   }
   int32_t mrti_disable_callbacks(int64_t, mrti_buffer*)
   {
      return refused("mrti_disable_callbacks");
   }
   int32_t mrti_state(int64_t, int32_t*, mrti_buffer*)
   {
      return refused("mrti_state");
   }
   int32_t mrti_within_callback(int64_t, int32_t*, mrti_buffer*)
   {
      return refused("mrti_within_callback");
   }
   int32_t mrti_call(int64_t, mrti_bytes const*, size_t, mrti_buffer*, mrti_buffer*)
   {
      return refused("mrti_call");
   }
   int32_t mrti_send(int64_t, int32_t, mrti_message const*, mrti_buffer*, mrti_buffer*)
   {
      return refused("mrti_send");
   }
   int32_t mrti_embedded_new(mrti_bytes, double, int64_t*, mrti_buffer*)
   {
      return refused("mrti_embedded_new");
   }
   int32_t mrti_embedded_shared(int64_t*, mrti_buffer*)
   {
      return refused("mrti_embedded_shared");
   }
   void mrti_embedded_free(int64_t)
   {
      called.push_back("mrti_embedded_free");
   }
   int32_t mrti_embedded_register(int64_t, mrti_bytes, mrti_buffer*)
   {
      return refused("mrti_embedded_register");
   }
   int32_t mrti_embedded_unregister(int64_t, mrti_bytes, int32_t*, mrti_buffer*)
   {
      return refused("mrti_embedded_unregister");
   }
   int32_t mrti_embedded_set_fom_url_policy(int64_t, int32_t, mrti_bytes, mrti_buffer*)
   {
      return refused("mrti_embedded_set_fom_url_policy");
   }
   int32_t mrti_embedded_fom_url_policy(int64_t, int32_t*, mrti_buffer*, mrti_buffer*)
   {
      return refused("mrti_embedded_fom_url_policy");
   }
   int32_t mrti_embedded_set_fom_url_timeout(int64_t, double, mrti_buffer*)
   {
      return refused("mrti_embedded_set_fom_url_timeout");
   }
   int32_t mrti_embedded_fom_url_timeout(int64_t, double*, mrti_buffer*)
   {
      return refused("mrti_embedded_fom_url_timeout");
   }
}

namespace
{
   // Everything of the library that reaches the core without an object made before, and what it calls there first.
   struct Entry
   {
      char const* name;
      std::function<void()> call;
      char const* first;
   };

   std::vector<Entry> const entries{
      {"RTIambassadorFactory",
       [] { static_cast<void>(rti1516_2025::RTIambassadorFactory().createRTIambassador()); }, "mrti_ambassador_new"},
      {"rtiVersion", [] { static_cast<void>(rti1516_2025::rtiVersion()); }, "mrti_core_version"},
      {"EmbeddedRti", [] { EmbeddedRti rti; }, "mrti_embedded_new"},
      {"EmbeddedRti with settings", [] { EmbeddedRti rti{EmbeddedRti::Settings().withPassword(L"secret")}; },
       "mrti_embedded_new"},
      {"EmbeddedRti::shared", [] { static_cast<void>(EmbeddedRti::shared()); }, "mrti_embedded_shared"}};

   std::string failureOf(std::function<void()> const& call)
   {
      try {
         call();
      } catch (rti1516_2025::RTIinternalError const& error) {
         return microrti::internal::toUtf8(error.what());
      }
      return "no failure";
   }
}

TEST_CASE("the core of another version is refused before anything is asked of it")
{
   for (std::uint32_t const other : {MRTI_ABI_VERSION - 1, MRTI_ABI_VERSION + 1}) {
      for (Entry const& entry : entries) {
         CAPTURE(entry.name);
         version = other;
         called.clear();
         CHECK(failureOf(entry.call)
               == "the core of the library is of another version: interface " + std::to_string(other) + " instead of "
                     + std::to_string(MRTI_ABI_VERSION));
         CHECK(called.empty());
      }
   }
   version = MRTI_ABI_VERSION;
}

TEST_CASE("the core of the same version is asked")
{
   for (Entry const& entry : entries) {
      CAPTURE(entry.name);
      called.clear();
      CHECK(failureOf(entry.call) == "");
      REQUIRE(called.size() == 1);
      CHECK(called.front() == entry.first);
   }
}
