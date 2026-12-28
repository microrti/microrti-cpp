// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The end of the process with the core in use: `exit_program <scenario>` returns 0 when it went as the
// header promises. Each scenario calls `exit(1)`; the last destructor to run makes it a success.

#include "core.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <memory>

#ifdef _MSC_VER
// The destructor of Verdict does not return: it gives the status of the process.
#pragma warning(disable : 4722)
#endif

using namespace core;

namespace
{
   // What the action at the end found, for the verdict.
   int released = -1;
   bool inProgress = true;
   std::vector<std::string> outcomes;

   // Constructed before the objects that act at the end, destroyed after them.
   struct Verdict
   {
      std::vector<std::function<bool()>> checks;

      ~Verdict()
      {
         for (size_t i = 0; i < checks.size(); ++i) {
            if (!checks[i]()) {
               std::fprintf(stderr, "check %u of the end of the process failed\n", static_cast<unsigned>(i + 1));
               std::_Exit(2);
            }
         }
         std::_Exit(checks.empty() ? 3 : 0);
      }
   };

   Verdict verdict;

   // Does something when the static objects are destroyed.
   struct AtTheEnd
   {
      std::function<void()> action;

      ~AtTheEnd()
      {
         if (action) {
            action();
         }
      }
   };

   // What a federate would have: destroyed after `end`, whose action must therefore end the connection.
   std::unique_ptr<Receiver> receiver(new Receiver);
   AtTheEnd end;

   void connected(int64_t id, int32_t model)
   {
      if (!Rti(id).connect(model, *receiver).empty()) {
         std::_Exit(4);
      }
   }

   void freeAndLook(int64_t id)
   {
      mrti_ambassador_free(id);
      released = receiver->released();
      inProgress = receiver->inProgress();
   }

   // A static ambassador, freed while the thread of the core is inside a callback.
   void staticAmbassador()
   {
      static Signal begun;
      int64_t const id = newMock();
      connected(id, MRTI_IMMEDIATE);
      receiver->during = [](std::string const&) {
         begun.set();
         std::this_thread::sleep_for(std::chrono::milliseconds(200));
         return std::string();
      };
      end.action = [id] { freeAndLook(id); };
      verdict.checks = {[] { return released == 1; }, [] { return !inProgress; },
                        [] { return mrti_live_ambassadors() == 0; }};
      Rti(id).push(federationSaved);
      begun.wait();
   }

   // Another thread made the ambassador: this one enters the core for the first time while it exits.
   void firstUse()
   {
      std::thread([] {
         int64_t const id = newMock();
         connected(id, MRTI_IMMEDIATE);
         end.action = [id] { freeAndLook(id); };
      }).join();
      verdict.checks = {[] { return released == 1; }, [] { return !inProgress; }};
   }

   // The destructor of a static federate resigns, evokes what is left and disconnects.
   void services()
   {
      static int64_t rtiInside = 0;
      static int64_t id = 0;
      static size_t evoked = 0;
      static int releasedAgain = 0;
      static int64_t embedded = 0;
      {
         Buffer failure;
         mrti_embedded_new(nothing, 0.001, &rtiInside, failure);
         mrti_ambassador_new_embedded(rtiInside, &id, failure);
      }
      connected(id, MRTI_EVOKED);
      outcomes = {Rti(id).call(listFederationExecutions)};
      end.action = [] {
         Rti rti(id);
         size_t const before = receiver->count();
         outcomes = {rti.state() == 1 ? "" : "not connected",
                     rti.evoke(0),
                     rti.call(createFederationExecution, field(1, "End") + field(2, fomModule())),
                     rti.join("one", "End"),
                     rti.resign(),
                     rti.call(destroyFederationExecution, field(1, "End")),
                     rti.disconnect()};
         evoked = receiver->count() - before;
         released = receiver->released();
         // A new connection, too, until the ambassador is freed.
         outcomes.push_back(rti.connect(MRTI_IMMEDIATE, *receiver));
         mrti_ambassador_free(id);
         mrti_embedded_free(rtiInside);
         releasedAgain = receiver->released();
         embedded = mrti_live_embedded();
         // What cannot be done is a failure, not a panic.
         outcomes.push_back(rti.evoke(0) == "RTIinternalError" ? "" : "a number that was freed");
      };
      verdict.checks = {[] { return outcomes == std::vector<std::string>(9); }, [] { return evoked == 1; },
                        [] { return released == 1; }, [] { return releasedAgain == 2; },
                        [] { return embedded == 0; }};
   }

   // Nothing is freed: callbacks go on, an RTI ticks, a thread evokes, another one waits for the RTI.
   void nothingFreed()
   {
      static Receiver& kept = *new Receiver;
      Buffer failure;
      int64_t embedded = 0;
      mrti_embedded_new(nothing, 0.001, &embedded, failure);
      for (int32_t const model : {MRTI_EVOKED, MRTI_IMMEDIATE}) {
         int64_t id = 0;
         mrti_ambassador_new_embedded(embedded, &id, failure);
         Rti(id).connect(model, kept);
         std::thread([id] {
            for (;;) {
               Rti(id).call(listFederationExecutions);
               Rti(id).evoke(0.001);
            }
         }).detach();
      }
      int64_t const waiting = newMock();
      Rti(waiting).connect(MRTI_EVOKED, kept);
      mrti_mock_push_no_reply(waiting, failure);
      std::thread([waiting] { Rti(waiting).call(listFederationExecutions); }).detach();
      end.action = [] { std::this_thread::sleep_for(std::chrono::milliseconds(50)); };
      verdict.checks = {[] { return kept.count() > 100; }, [] { return kept.released() == 0; }};
      kept.waitFor(100);
   }

   // `exit` called by a callback, with a static ambassador.
   void withinCallback(int32_t model)
   {
      static int64_t id = 0;
      id = newMock();
      connected(id, model);
      receiver->during = [](std::string const&) -> std::string { std::exit(1); };
      end.action = [] {
         outcomes = {Rti(id).disconnect(), Rti(id).resign(), Rti(id).evoke(0)};
         freeAndLook(id);
         // The callback that called `exit` still counts as one in progress: its receiver stays.
         receiver.release();
      };
      verdict.checks = {
         [] { return outcomes == std::vector<std::string>(3, "CallNotAllowedFromWithinCallback"); },
         [] { return released == 0; }, [] { return inProgress; }, [] { return mrti_live_ambassadors() == 0; }};
      Rti(id).push(federationSaved);
      Rti(id).evoke(0);
      std::this_thread::sleep_for(patience);
   }

   // Another thread calls `exit` while the main one evokes.
   void otherThread()
   {
      static int64_t id = 0;
      id = newMock();
      connected(id, MRTI_EVOKED);
      end.action = [] { freeAndLook(id); };
      verdict.checks = {[] { return released == 1; }, [] { return !inProgress; }};
      std::thread([] {
         // It has used the core before.
         Rti(id).push(federationSaved);
         receiver->waitFor(1);
         std::exit(1);
      }).detach();
      for (;;) {
         if (!Rti(id).evoke(1e9).empty()) {
            // Freed: this thread has nothing more to do.
            std::this_thread::sleep_for(patience);
         }
      }
   }
}

int main(int count, char** arguments)
{
   std::string const scenario = count > 1 ? arguments[1] : "";
   if (scenario == "static") {
      staticAmbassador();
   } else if (scenario == "first-use") {
      firstUse();
   } else if (scenario == "services") {
      services();
   } else if (scenario == "nothing-freed") {
      nothingFreed();
   } else if (scenario == "callback-evoked") {
      withinCallback(MRTI_EVOKED);
   } else if (scenario == "callback-immediate") {
      withinCallback(MRTI_IMMEDIATE);
   } else if (scenario == "other-thread") {
      otherThread();
   }
   return 1;
}
