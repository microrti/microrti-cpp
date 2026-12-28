// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The RTIs inside the process, and federates of one of them.

#include <doctest.h>

#include <memory>

#include "core.h"

using namespace core;

namespace
{
   std::string const internalError = "RTIinternalError";

   // The name of the exception, empty for a success.
   template <typename Function>
   std::string outcome(Function function)
   {
      Buffer failure;
      return function(static_cast<mrti_buffer*>(failure)) == MRTI_OK ? std::string() : failure.name();
   }

   std::string registerScheme(int64_t embedded, std::string const& scheme)
   {
      return outcome([&](mrti_buffer* failure) { return mrti_embedded_register(embedded, lend(scheme), failure); });
   }

   // Whether the scheme led to this RTI.
   bool unregister(int64_t embedded, std::string const& scheme)
   {
      int32_t removed = -1;
      REQUIRE(outcome([&](mrti_buffer* failure) {
                 return mrti_embedded_unregister(embedded, lend(scheme), &removed, failure);
              })
              == "");
      REQUIRE((removed == 0 || removed == 1));
      return removed == 1;
   }

   int64_t shared()
   {
      int64_t id = 0;
      REQUIRE(outcome([&](mrti_buffer* failure) { return mrti_embedded_shared(&id, failure); }) == "");
      return id;
   }

   std::string create(Rti& rti, std::string const& federation, std::string const& module = fomModule())
   {
      return rti.call(createFederationExecution, field(1, federation) + field(2, module));
   }
}

TEST_CASE("an RTI has its number until it is freed")
{
   int64_t const before = mrti_live_embedded();
   int64_t id = 0;
   {
      Embedded const embedded;
      id = embedded.id;
      CHECK(mrti_live_embedded() == before + 1);
   }
   CHECK(mrti_live_embedded() == before);
   int64_t ambassador = 0;
   int32_t number = 0;
   double limit = 0;
   std::string const text = "text";
   std::vector<std::string> const refused{
      outcome([&](mrti_buffer* failure) { return mrti_ambassador_new_embedded(id, &ambassador, failure); }),
      registerScheme(id, "gone"),
      outcome([&](mrti_buffer* failure) { return mrti_embedded_unregister(id, lend(text), &number, failure); }),
      outcome([&](mrti_buffer* failure) { return mrti_embedded_set_fom_url_policy(id, 0, nothing, failure); }),
      outcome([&](mrti_buffer* failure) { return mrti_embedded_fom_url_policy(id, &number, nullptr, failure); }),
      outcome([&](mrti_buffer* failure) { return mrti_embedded_set_fom_url_timeout(id, 1, failure); }),
      outcome([&](mrti_buffer* failure) { return mrti_embedded_fom_url_timeout(id, &limit, failure); })};
   CHECK(refused == std::vector<std::string>(7, internalError));
   CHECK(ambassador == 0);
   mrti_embedded_free(id);
   mrti_embedded_free(0);
   mrti_embedded_free(-1);
   CHECK(mrti_live_embedded() == before);
}

TEST_CASE("the password of an RTI")
{
   int64_t id = 0;
   std::string const password = "open sesame";
   REQUIRE(outcome([&](mrti_buffer* failure) { return mrti_embedded_new(lend(password), 0.01, &id, failure); })
           == "");
   int64_t number = 0;
   REQUIRE(outcome([&](mrti_buffer* failure) { return mrti_ambassador_new_embedded(id, &number, failure); }) == "");
   Receiver receiver;
   Ambassador rti(number);
   CHECK(rti.connect(MRTI_EVOKED, receiver) == "Unauthorized");
   auto connect = [&](std::string const& given) {
      // HLAplainTextPassword: a HLAunicodeString, big endian.
      std::string data{'\0', '\0', '\0', static_cast<char>(given.size())};
      for (char const c : given) {
         data += '\0';
         data += c;
      }
      std::string const credentials = field(1, "HLAplainTextPassword") + field(2, data);
      return outcome([&](mrti_buffer* failure) {
         return mrti_connect(rti.id, MRTI_EVOKED, Receiver::deliver, Receiver::release, &receiver, nothing,
                             lend(credentials), nullptr, failure);
      });
   };
   CHECK(connect("closed") == "Unauthorized");
   CHECK(receiver.released() == 2);
   CHECK(connect(password) == "");
   CHECK(rti.state() == 1);
   mrti_embedded_free(id);

   std::string const noText = "\xff";
   CHECK(outcome([&](mrti_buffer* failure) { return mrti_embedded_new(lend(noText), 0, &id, failure); })
         == internalError);
}

TEST_CASE("an RTI lives as long as an ambassador made from it")
{
   auto embedded = std::unique_ptr<Embedded>(new Embedded);
   Receiver receiver;
   Ambassador first(embedded->ambassador());
   Ambassador second(embedded->ambassador());
   REQUIRE(first.connect(MRTI_EVOKED, receiver) == "");
   REQUIRE(create(first, "Lunch") == "");
   embedded.reset();
   // The second one connects afterwards, and finds the federation execution of the first.
   REQUIRE(second.connect(MRTI_EVOKED, receiver) == "");
   CHECK(create(second, "Lunch") == "FederationExecutionAlreadyExists");
}

TEST_CASE("an address scheme leads to the RTI it was registered for")
{
   Embedded const one;
   Embedded const other;
   Receiver receiver;
   auto reached = [&](Embedded const& embedded, std::string const& address) {
      Ambassador rti(newAmbassador());
      Ambassador direct(embedded.ambassador());
      REQUIRE(direct.connect(MRTI_EVOKED, receiver) == "");
      REQUIRE(create(direct, "Mark") == "");
      std::string const connected = rti.connect(MRTI_EVOKED, receiver, address);
      bool const same = connected.empty() && create(rti, "Mark") == "FederationExecutionAlreadyExists";
      if (connected.empty()) {
         rti.call(destroyFederationExecution, field(1, "Mark"));
      }
      direct.call(destroyFederationExecution, field(1, "Mark"));
      return same;
   };
   CHECK(registerScheme(one.id, "Native-Test") == "");
   CHECK(reached(one, "native-test:"));
   CHECK(reached(one, "NATIVE-TEST:anything"));
   CHECK_FALSE(reached(other, "native-test:"));
   CHECK(registerScheme(other.id, "native-test") == "");
   CHECK(reached(other, "native-test:"));
   // It no longer leads to the first one, which cannot remove it.
   CHECK_FALSE(unregister(one.id, "native-test"));
   CHECK(reached(other, "native-test:"));
   CHECK(unregister(other.id, "NATIVE-test"));
   CHECK_FALSE(unregister(other.id, "native-test"));
   Ambassador rti(newAmbassador());
   CHECK(rti.connect(MRTI_EVOKED, receiver, "native-test://x") == "ConnectionFailed");

   CHECK(outcome([&](mrti_buffer* failure) { return mrti_embedded_register(one.id, nothing, failure); })
         == internalError);
   CHECK(outcome([&](mrti_buffer* failure) {
            return mrti_embedded_unregister(one.id, nothing, nullptr, failure);
         })
         == internalError);
}

// One test case: it is about the state of the whole process, in this order.
TEST_CASE("the address embedded: leads to the RTI of the process, unless the federate gives it another")
{
   Receiver receiver;
   auto reaches = [&](int64_t embedded) {
      Ambassador direct(created([&](int64_t* id, mrti_buffer* failure) {
         return mrti_ambassador_new_embedded(embedded, id, failure);
      }));
      Ambassador rti(newAmbassador());
      REQUIRE(direct.connect(MRTI_EVOKED, receiver) == "");
      REQUIRE(rti.connect(MRTI_EVOKED, receiver, "embedded:") == "");
      REQUIRE(create(direct, "Mark") == "");
      bool const same = create(rti, "Mark") == "FederationExecutionAlreadyExists";
      rti.call(destroyFederationExecution, field(1, "Mark"));
      direct.call(destroyFederationExecution, field(1, "Mark"));
      return same;
   };
   // Before anything asked for the shared one: the choice of the federate stands.
   {
      Embedded const mine;
      REQUIRE(registerScheme(mine.id, "embedded") == "");
      CHECK(reaches(mine.id));
      CHECK(shared() > 0);
      CHECK(reaches(mine.id));
      CHECK_FALSE(reaches(shared()));
      CHECK(unregister(mine.id, "embedded"));
   }
   CHECK(reaches(shared()));
   int64_t const id = shared();
   CHECK(shared() == id);
   // It is never released.
   mrti_embedded_free(id);
   CHECK(shared() == id);
   CHECK(reaches(id));
   // Even when its registration is removed, the address finds it again.
   CHECK(unregister(id, "embedded"));
   CHECK(reaches(id));
}

TEST_CASE("which FOM modules named by URL an RTI reads, and for how long")
{
   Embedded const embedded;
   int32_t kind = -1;
   Buffer directory;
   auto set = [&](int32_t policy, mrti_bytes path) {
      return outcome([&](mrti_buffer* failure) {
         return mrti_embedded_set_fom_url_policy(embedded.id, policy, path, failure);
      });
   };
   auto get = [&] {
      return outcome([&](mrti_buffer* failure) {
         return mrti_embedded_fom_url_policy(embedded.id, &kind, directory, failure);
      });
   };
   CHECK(get() == "");
   CHECK(kind == MRTI_FOM_URLS_UNRESTRICTED);
   CHECK(set(MRTI_FOM_URLS_REFUSED, nothing) == "");
   CHECK(get() == "");
   CHECK(kind == MRTI_FOM_URLS_REFUSED);
   CHECK_FALSE(directory.given());
   Receiver receiver;
   Ambassador rti(embedded.ambassador());
   REQUIRE(rti.connect(MRTI_EVOKED, receiver) == "");
   CHECK(create(rti, "Lunch", field(3, "file:///nowhere.xml")) == "CouldNotOpenFOM");

   std::string const here = MICRORTI_NATIVE_DIR;
   CHECK(set(MRTI_FOM_URLS_DIRECTORY, lend(here)) == "");
   CHECK(get() == "");
   CHECK(kind == MRTI_FOM_URLS_DIRECTORY);
   CHECK(directory.text().find("native") != std::string::npos);
   CHECK(set(MRTI_FOM_URLS_DIRECTORY, nothing) == internalError);
   std::string const missing = here + "/no-such-directory";
   CHECK(set(MRTI_FOM_URLS_DIRECTORY, lend(missing)) == internalError);
   CHECK(set(3, nothing) == internalError);
   // What was refused changed nothing.
   CHECK(get() == "");
   CHECK(kind == MRTI_FOM_URLS_DIRECTORY);

   double limit = 0;
   auto timeout = [&] {
      return outcome([&](mrti_buffer* failure) {
         return mrti_embedded_fom_url_timeout(embedded.id, &limit, failure);
      });
   };
   CHECK(timeout() == "");
   CHECK(limit > 0);
   CHECK(outcome([&](mrti_buffer* failure) { return mrti_embedded_set_fom_url_timeout(embedded.id, 2.5, failure); })
         == "");
   CHECK(timeout() == "");
   CHECK(limit == 2.5);
   // The policy is still the same.
   CHECK(get() == "");
   CHECK(kind == MRTI_FOM_URLS_DIRECTORY);
}

TEST_CASE("two federates exchange interactions, one evokes its callbacks and the other gets them at once")
{
   Embedded const embedded;
   Receiver evoked;
   Receiver immediate;
   Ambassador alice(embedded.ambassador());
   Ambassador bob(embedded.ambassador());
   REQUIRE(alice.connect(MRTI_EVOKED, evoked) == "");
   REQUIRE(bob.connect(MRTI_IMMEDIATE, immediate) == "");
   REQUIRE(create(alice, "Lunch") == "");
   REQUIRE(alice.join("alice", "Lunch") == "");
   std::string const aliceHandle = content(alice.answer, 1);
   REQUIRE(bob.join("bob", "Lunch") == "");
   std::string const bobHandle = content(bob.answer, 1);
   CHECK(aliceHandle != bobHandle);
   CHECK(content(bob.answer, 2) == "HLAfloat64Time");

   REQUIRE(alice.call(getInteractionClassHandle, field(1, "HLAinteractionRoot.Hail")) == "");
   std::string const hail = field(1, content(alice.answer, 1));
   CHECK(alice.call(getInteractionClassHandle, field(1, "HLAinteractionRoot.Unknown")) == "NameNotFound");
   for (Rti* const rti : {static_cast<Rti*>(&alice), static_cast<Rti*>(&bob)}) {
      REQUIRE(rti->call(publishInteractionClass, hail) == "");
      REQUIRE(rti->call(subscribeInteractionClass, hail) == "");
   }

   // Bob answers from within the callback, on the thread of the core.
   std::string answered = "nothing yet";
   immediate.during = [&](std::string const& request) {
      if (alternative(request) == receiveInteraction) {
         answered = Rti(bob.id).call(sendInteraction, hail + field(2, "") + field(3, "back"));
      }
      return std::string();
   };
   REQUIRE(alice.call(sendInteraction, hail + field(2, "") + field(3, "hello")) == "");
   auto received = [](Receiver& receiver) {
      for (Receiver::Callback const& callback : receiver.callbacks()) {
         if (alternative(callback.request) == receiveInteraction) {
            return content(callback.request, receiveInteraction);
         }
      }
      return std::string();
   };
   REQUIRE(eventually([&] { return alice.evoke(0.01) == "" && !received(evoked).empty(); }));
   CHECK(content(received(immediate), 3) == "hello");
   CHECK(content(received(immediate), 5) == aliceHandle);
   CHECK(content(received(evoked), 3) == "back");
   CHECK(content(received(evoked), 5) == bobHandle);
   for (Receiver::Callback const& callback : evoked.callbacks()) {
      CHECK(callback.timeName == "HLAfloat64Time");
      CHECK(callback.thread == std::this_thread::get_id());
   }

   CHECK(alice.disconnect() == "FederateIsExecutionMember");
   CHECK(evoked.released() == 0);
   CHECK(alice.resign() == "");
   // Closing resigns the other one, and the federation execution can end.
   CHECK(bob.close() == "");
   CHECK(answered == "");
   CHECK(immediate.released() == 1);
   CHECK(alice.call(destroyFederationExecution, field(1, "Lunch")) == "");
   CHECK(alice.disconnect() == "");
   CHECK(evoked.released() == 1);
}
