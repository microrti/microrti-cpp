// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// Callbacks in progress on several threads that each wait for the next one: the thread that would close the
// circle does not wait, all the others do.

#include <doctest.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <memory>

#include "core.h"

using namespace core;

// What a callback uses is declared before the ambassadors, whose end waits for it. Within a callback `require`
// takes the place of REQUIRE, whose exception must not enter the core.

namespace
{
   std::string disable(int64_t id)
   {
      Buffer failure;
      return mrti_disable_callbacks(id, failure) == MRTI_OK ? std::string() : failure.name();
   }

   std::string enable(int64_t id)
   {
      Buffer failure;
      return mrti_enable_callbacks(id, failure) == MRTI_OK ? std::string() : failure.name();
   }

   std::string release(int64_t id)
   {
      mrti_ambassador_free(id);
      return std::string();
   }

   using Function = std::string (*)(int64_t);

   // What waits for the callback in progress of an ambassador.
   std::vector<std::pair<char const*, Function>> const waiting{
      {"disconnect", [](int64_t id) { return Rti(id).disconnect(); }},
      {"close", [](int64_t id) { return Rti(id).close(); }},
      {"free", release},
      {"disable", disable},
   };

   // A thread in a circle never comes back: nothing could be destroyed after that.
   void require(bool returned, char const* what)
   {
      if (!returned) {
         std::fprintf(stderr, "still waiting after %d s: %s\n", static_cast<int>(patience.count()), what);
         std::_Exit(1);
      }
   }

   // For less time than a sleep takes: those of Windows all end with the same tick of its clock, and threads that
   // sleep then go on in step.
   void keepBusy(std::chrono::microseconds duration)
   {
      auto const end = std::chrono::steady_clock::now() + duration;
      while (std::chrono::steady_clock::now() < end) {
      }
   }

   // Several threads that wait for one another once.
   class Meeting
   {
   public:
      explicit Meeting(size_t expected) : _expected(expected)
      {
      }

      void arrive()
      {
         if (++_arrived == _expected) {
            _all.set();
         }
         require(_all.wait(), "the callbacks do not all begin");
      }

   private:
      size_t const _expected;
      std::atomic<size_t> _arrived{0};
      Signal _all;
   };

   // Evokes the callbacks of an ambassador until told to stop.
   class Evoker
   {
   public:
      explicit Evoker(int64_t id)
         : _thread([this, id] {
              Rti rti(id);
              while (!_stop) {
                 rti.evokeMultiple(0.01, 0.01);
              }
           })
      {
      }

      ~Evoker()
      {
         _stop = true;
         _thread.join();
      }

   private:
      std::atomic<bool> _stop{false};
      std::thread _thread;
   };

   // One federate of a circle: its callback acts on the ambassador of the next one.
   struct Member
   {
      Receiver receiver;
      int64_t id = 0;
      std::string outcome = "not done";
      // What was true when the function returned.
      bool nextInProgress = false;
      int nextReleased = -1;
      size_t nextCount = 0;
      std::string service;
      Signal done;
      std::unique_ptr<Evoker> evoker;
   };

   void circle(size_t size, int32_t model, Function function, bool ends, bool frees)
   {
      int64_t const before = mrti_live_ambassadors();
      std::vector<std::unique_ptr<Member>> members;
      // This thread too: it has to be done with the ambassadors before one of them is freed.
      Meeting meeting(size + 1);
      for (size_t i = 0; i < size; ++i) {
         members.emplace_back(new Member);
         members[i]->id = newMock();
      }
      for (size_t i = 0; i < size; ++i) {
         Member& self = *members[i];
         Member& next = *members[(i + 1) % size];
         auto first = std::make_shared<std::atomic<bool>>(true);
         self.receiver.during = [&, first, function](std::string const&) {
            if (first->exchange(false)) {
               meeting.arrive();
               self.outcome = function(next.id);
               self.nextInProgress = next.receiver.inProgress();
               self.nextReleased = next.receiver.released();
               self.nextCount = next.receiver.count();
               self.service = Rti(next.id).call(listFederationExecutions);
               self.done.set();
            }
            return std::string();
         };
         REQUIRE(Rti(self.id).connect(model, self.receiver) == "");
         // The second one waits behind the first.
         REQUIRE(Rti(self.id).push(federationSaved) == "");
         REQUIRE(Rti(self.id).push(federationSaved) == "");
      }
      if (model == MRTI_EVOKED) {
         for (auto const& member : members) {
            member->evoker.reset(new Evoker(member->id));
         }
      }
      meeting.arrive();
      size_t early = 0;
      for (auto const& member : members) {
         require(member->done.wait(), "a circle of callbacks");
         CHECK(member->outcome == "");
         early += member->nextInProgress ? 1 : 0;
         if (ends) {
            CHECK(member->service == (frees ? "RTIinternalError" : "NotConnected"));
            // Who waited finds the context released; who did not finds it in use.
            CHECK(member->nextReleased == (member->nextInProgress ? 0 : 1));
         }
      }
      // Only the thread that closed the circle did not wait.
      CHECK(early == 1);
      for (size_t i = 0; i < size; ++i) {
         Member* const member = members[i].get();
         if (ends) {
            require(eventually([&] { return member->receiver.released() == 1; }), "a context is not released");
            CHECK(member->receiver.count() == 1);
         } else {
            // The second callback may have begun before Disable Callbacks took effect, not after it returned.
            require(eventually([&] { return !member->receiver.inProgress(); }), "a callback does not return");
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            CHECK(member->receiver.count() == members[(i + size - 1) % size]->nextCount);
            CHECK(enable(member->id) == "");
            CHECK(member->receiver.waitFor(2));
         }
         member->evoker.reset();
         mrti_ambassador_free(member->id);
         CHECK(member->receiver.released() == 1);
         CHECK_FALSE(member->receiver.afterRelease());
         CHECK(member->receiver.overlap() == 1);
      }
      CHECK(mrti_live_ambassadors() == before);
   }

   // Long enough for the other callback to begin to wait. Were it not, the roles would change: no harm.
   void grace()
   {
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
   }
}

TEST_CASE("callbacks that wait for each other in a circle all return")
{
   for (size_t const size : {size_t(2), size_t(3), size_t(5)}) {
      for (int32_t const model : {MRTI_IMMEDIATE, MRTI_EVOKED}) {
         for (auto const& function : waiting) {
            std::string const name = function.first;
            CAPTURE(size);
            CAPTURE(model);
            CAPTURE(name);
            circle(size, model, function.second, name != "disable", name == "free");
         }
      }
   }
}

TEST_CASE("the callbacks of a lost connection that end each other's ambassador all return")
{
   for (size_t const size : {size_t(2), size_t(3)}) {
      for (auto const& function : waiting) {
         std::string const name = function.first;
         CAPTURE(size);
         CAPTURE(name);
         std::vector<std::unique_ptr<Member>> members;
         Meeting meeting(size + 1);
         for (size_t i = 0; i < size; ++i) {
            members.emplace_back(new Member);
            members[i]->id = newMock();
         }
         for (size_t i = 0; i < size; ++i) {
            Member& self = *members[i];
            Member& next = *members[(i + 1) % size];
            self.receiver.during = [&, function](std::string const&) {
               meeting.arrive();
               self.outcome = function.second(next.id);
               self.done.set();
               return std::string();
            };
            REQUIRE(Rti(self.id).connect(MRTI_IMMEDIATE, self.receiver) == "");
         }
         for (auto const& member : members) {
            Buffer failure;
            REQUIRE(mrti_mock_lose_connection(member->id, lend("the RTI vanished"), failure) == MRTI_OK);
         }
         meeting.arrive();
         for (auto const& member : members) {
            require(member->done.wait(), "a circle of lost connections");
            CHECK(member->outcome == "");
         }
         for (auto const& member : members) {
            mrti_ambassador_free(member->id);
            require(eventually([&] { return member->receiver.released() == 1; }), "a context is not released");
            CHECK(member->receiver.count() == 1);
            CHECK(alternative(member->receiver.callbacks()[0].request) == connectionLost);
            CHECK_FALSE(member->receiver.afterRelease());
         }
      }
   }
}

TEST_CASE("without a circle a callback still waits for the one of another ambassador")
{
   for (auto const& function : waiting) {
      CAPTURE(function.first);
      Signal begun;
      Signal go;
      Signal done;
      std::atomic<bool> returned{false};
      bool inProgress = true;
      Receiver receiver;
      Receiver other;
      Ambassador rti(newMock());
      Ambassador busy(newMock());
      other.during = [&](std::string const&) {
         begun.set();
         go.wait();
         return std::string();
      };
      receiver.during = [&](std::string const&) {
         function.second(busy.id);
         inProgress = other.inProgress();
         returned = true;
         done.set();
         return std::string();
      };
      REQUIRE(rti.connect(MRTI_IMMEDIATE, receiver) == "");
      REQUIRE(busy.connect(MRTI_IMMEDIATE, other) == "");
      busy.push(federationSaved);
      REQUIRE(begun.wait());
      rti.push(federationSaved);
      REQUIRE(receiver.waitFor(1));
      grace();
      CHECK_FALSE(returned);
      go.set();
      require(done.wait(), "a callback that waits for another one");
      CHECK_FALSE(inProgress);
   }
}

TEST_CASE("a disconnect that the RTI refuses, or a disable during a save, says so in a circle too")
{
   std::string refused;
   std::string saving;
   Signal saveBegun;
   Signal oneDone;
   Signal twoDone;
   Receiver first;
   Receiver second;
   Ambassador one(newMock());
   Ambassador two(newMock());
   Buffer failure;
   first.during = [&](std::string const& request) {
      if (alternative(request) == initiateFederateSave) {
         saveBegun.set();
         return std::string();
      }
      require(second.waitFor(1), "the other callback");
      Rti(two.id).close();
      oneDone.set();
      return std::string();
   };
   second.during = [&](std::string const&) {
      require(first.waitFor(2), "the other callback");
      grace();
      refused = Rti(one.id).disconnect();
      saving = disable(one.id);
      twoDone.set();
      return std::string();
   };
   REQUIRE(one.connect(MRTI_IMMEDIATE, first) == "");
   REQUIRE(one.join("one", "Saved") == "");
   REQUIRE(one.push(initiateFederateSave, field(1, "label")) == "");
   REQUIRE(saveBegun.wait());
   REQUIRE(mrti_mock_push_exception(one.id, lend("FederateIsExecutionMember"), lend("joined"), failure)
           == MRTI_OK);
   REQUIRE(two.connect(MRTI_IMMEDIATE, second) == "");
   REQUIRE(one.push(announceSynchronizationPoint, field(1, "point")) == "");
   REQUIRE(two.push(announceSynchronizationPoint, field(1, "point")) == "");
   require(oneDone.wait(), "the first callback");
   require(twoDone.wait(), "the second callback");
   CHECK(refused == "FederateIsExecutionMember");
   CHECK(saving == "SaveInProgress");
   // Neither changed anything: the connection goes on.
   REQUIRE(one.push(federationSaved) == "");
   CHECK(first.waitFor(3));
   CHECK(one.state() == 2);
}

TEST_CASE("an evoke function and a Connect that would close a circle do not wait")
{
   std::string evoked = "not done";
   std::string connected = "not done";
   Signal oneDone;
   Signal twoDone;
   Receiver third;
   Receiver first;
   Receiver second;
   Ambassador one(newMock());
   Ambassador two(newMock());
   // `one` is delivered by this thread, which evokes.
   first.during = [&](std::string const&) {
      require(second.waitFor(1), "the other callback");
      grace();
      Rti other(two.id);
      evoked = other.evoke(1e9);
      connected = other.connect(MRTI_IMMEDIATE, third) + ": " + other.details;
      oneDone.set();
      return std::string();
   };
   second.during = [&](std::string const&) {
      require(first.waitFor(1), "the other callback");
      Rti(two.id).close();
      Rti(one.id).close();
      twoDone.set();
      return std::string();
   };
   REQUIRE(one.connect(MRTI_EVOKED, first) == "");
   REQUIRE(two.connect(MRTI_EVOKED, second) == "");
   REQUIRE(one.push(federationSaved) == "");
   REQUIRE(two.push(federationSaved) == "");
   {
      Evoker const evoker(one.id);
      Evoker const other(two.id);
      require(oneDone.wait(), "an evoke inside a callback");
      require(twoDone.wait(), "a close inside a callback");
   }
   CHECK(evoked == "");
   CHECK(connected == "RTIinternalError: the callback in progress of the last connection waits for this one");
   // A Connect that fails releases its context.
   CHECK(third.released() == 1);
   CHECK(first.count() == 1);
}

TEST_CASE("Connect on a connected ambassador says so in a circle too")
{
   std::string again = "not done";
   std::string ended = "not done";
   Signal oneDone;
   Signal twoDone;
   Receiver third;
   Receiver first;
   Receiver second;
   Ambassador one(newMock());
   Ambassador two(newMock());
   first.during = [&](std::string const&) {
      require(second.waitFor(1), "the other callback");
      grace();
      again = Rti(two.id).connect(MRTI_IMMEDIATE, third);
      oneDone.set();
      return std::string();
   };
   second.during = [&](std::string const&) {
      if (second.count() == 1) {
         require(first.waitFor(1), "the other callback");
         ended = Rti(one.id).disconnect();
         twoDone.set();
      }
      return std::string();
   };
   REQUIRE(one.connect(MRTI_IMMEDIATE, first) == "");
   REQUIRE(two.connect(MRTI_IMMEDIATE, second) == "");
   REQUIRE(one.push(federationSaved) == "");
   REQUIRE(two.push(federationSaved) == "");
   require(oneDone.wait(), "a Connect inside a callback");
   require(twoDone.wait(), "a disconnect inside a callback");
   CHECK(again == "AlreadyConnected");
   CHECK(ended == "");
   CHECK(third.released() == 1);
   // The connection goes on, with the receiver it had.
   REQUIRE(two.push(federationSaved) == "");
   CHECK(second.waitFor(2));
   CHECK(third.count() == 0);
}

TEST_CASE("the callback that is waited for may be evoked by the one that waits")
{
   // The callback of `one` evokes `two`, whose callback closes `three`, whose callback closes `one`.
   Signal done[2];
   Receiver receivers[3];
   Ambassador one(newMock());
   Ambassador two(newMock());
   Ambassador three(newMock());
   receivers[0].during = [&](std::string const&) {
      Rti(two.id).evoke(60);
      return std::string();
   };
   receivers[1].during = [&](std::string const&) {
      require(receivers[2].waitFor(1), "the other callback");
      Rti(three.id).close();
      done[0].set();
      return std::string();
   };
   receivers[2].during = [&](std::string const&) {
      require(receivers[1].waitFor(1), "the other callback");
      Rti(one.id).close();
      done[1].set();
      return std::string();
   };
   REQUIRE(one.connect(MRTI_IMMEDIATE, receivers[0]) == "");
   REQUIRE(two.connect(MRTI_EVOKED, receivers[1]) == "");
   REQUIRE(three.connect(MRTI_IMMEDIATE, receivers[2]) == "");
   REQUIRE(two.push(federationSaved) == "");
   REQUIRE(three.push(federationSaved) == "");
   REQUIRE(one.push(federationSaved) == "");
   require(done[0].wait(), "a close inside an evoked callback");
   require(done[1].wait(), "a close of the ambassador that evokes");
   for (Receiver& receiver : receivers) {
      CHECK(receiver.count() == 1);
      CHECK_FALSE(receiver.afterRelease());
   }
}

TEST_CASE("a circle through a thread that waits for its turn to end the same connection")
{
   // Two threads end `busy`: one that delivers no callback, one inside the callback of `rti`. The callback of
   // `busy` ends `rti`.
   for (auto const& ending : waiting) {
      if (std::string(ending.first) == "disable") {
         continue;
      }
      CAPTURE(ending.first);
      Signal go;
      Signal done;
      Signal otherDone;
      Receiver receiver;
      Receiver other;
      Ambassador rti(newMock());
      Ambassador busy(newMock());
      other.during = [&](std::string const&) {
         go.wait();
         Rti(rti.id).close();
         otherDone.set();
         return std::string();
      };
      receiver.during = [&](std::string const&) {
         ending.second(busy.id);
         done.set();
         return std::string();
      };
      REQUIRE(rti.connect(MRTI_IMMEDIATE, receiver) == "");
      REQUIRE(busy.connect(MRTI_IMMEDIATE, other) == "");
      busy.push(federationSaved);
      REQUIRE(other.waitFor(1));
      std::thread outside([&] { Rti(busy.id).close(); });
      REQUIRE(eventually([&] { return Rti(busy.id).state() == 0; }));
      rti.push(federationSaved);
      REQUIRE(receiver.waitFor(1));
      grace();
      go.set();
      require(done.wait(), "an end inside a callback");
      require(otherDone.wait(), "the callback both wait for");
      outside.join();
      CHECK(other.released() == 1);
      CHECK_FALSE(other.afterRelease());
   }
}

TEST_CASE("who has the turn waits in every case, and the callback that waits for this turn does not")
{
   // `ends` has begun to end `busy`, and waits for the RTI. The callback of `rti` waits for its turn to end `busy`
   // too, and the callback of `busy` for the one of `rti`. No circle yet: it is closed when `ends` waits for the
   // callback of `busy`, and nobody in it waits for `ends` but for its turn.
   for (bool const withinCallback : {false, true}) {
      CAPTURE(withinCallback);
      Signal ended;
      Signal done;
      Signal endsDone;
      Receiver receiver;
      Receiver other;
      Receiver third;
      Ambassador rti(newMock());
      Ambassador busy(newMock());
      Ambassador ending(newMock());
      Buffer failure;
      bool endsWaited = false;
      std::string outcome = "not done";
      other.during = [&](std::string const&) {
         require(receiver.waitFor(1), "the other callback");
         grace();
         Rti(rti.id).close();
         ended.set();
         grace();
         endsWaited = !endsDone.isSet();
         return std::string();
      };
      receiver.during = [&](std::string const&) {
         Rti(busy.id).close();
         done.set();
         return std::string();
      };
      auto const ends = [&] {
         outcome = Rti(busy.id).disconnect();
         endsDone.set();
      };
      third.during = [&](std::string const&) {
         ends();
         return std::string();
      };
      REQUIRE(rti.connect(MRTI_IMMEDIATE, receiver) == "");
      REQUIRE(busy.connect(MRTI_IMMEDIATE, other) == "");
      REQUIRE(ending.connect(MRTI_IMMEDIATE, third) == "");
      REQUIRE(mrti_mock_push_no_reply(busy.id, failure) == MRTI_OK);
      busy.requests();
      std::thread outside;
      if (withinCallback) {
         REQUIRE(ending.push(federationSaved) == "");
      } else {
         outside = std::thread(ends);
      }
      REQUIRE(eventually([&] { return !busy.requests().empty(); }));
      REQUIRE(busy.push(federationSaved) == "");
      REQUIRE(other.waitFor(1));
      REQUIRE(rti.push(federationSaved) == "");
      REQUIRE(receiver.waitFor(1));
      grace();
      grace();
      CHECK_FALSE(done.isSet());
      CHECK_FALSE(ended.isSet());
      REQUIRE(mrti_mock_lose_connection(busy.id, lend("the RTI vanished"), failure) == MRTI_OK);
      require(done.wait(), "the callback that waits for its turn");
      require(ended.wait(), "the callback both wait for");
      require(endsDone.wait(), "who has the turn");
      if (outside.joinable()) {
         outside.join();
      }
      CHECK(outcome == "");
      CHECK(endsWaited);
      CHECK(other.released() == 1);
      CHECK(receiver.count() == 1);
      CHECK(other.count() == 1);
   }
}

TEST_CASE("a call that waits for no callback closes no circle")
{
   // The callback of `polling` calls again and again a function of `busy` that returns at once, and the callback of
   // `busy` frees `polling`: no circle, so the free waits, and what the first callback uses may be destroyed.
   struct Case
   {
      char const* name;
      Function function;
      std::string expected;
      // Also called by a thread outside the callbacks, for the two to wait for each other's turn.
      bool contended;
   };
   std::vector<Case> const cases{
      {"evoke in the immediate model", [](int64_t id) { return Rti(id).evoke(0); }, "", false},
      {"evoke several in the immediate model", [](int64_t id) { return Rti(id).evokeMultiple(0, 0); }, "", false},
      {"disable during a save", disable, "SaveInProgress", false},
      {"disconnect while joined",
       [](int64_t id) {
          Buffer failure;
          mrti_mock_push_exception(id, lend("FederateIsExecutionMember"), lend("joined"), failure);
          return Rti(id).disconnect();
       },
       "FederateIsExecutionMember", true},
   };
   for (Case const& one : cases) {
      std::string const name = one.name;
      CAPTURE(name);
      int early = 0;
      int wrong = 0;
      for (int round = 0; round < 40; ++round) {
         Signal begun;
         Signal saving;
         Signal over;
         std::atomic<bool> stop{false};
         std::unique_ptr<Receiver> polling(new Receiver);
         Receiver busy;
         Ambassador rti(newMock());
         int64_t const id = newMock();
         polling->during = [&](std::string const&) {
            begun.set();
            auto const end = std::chrono::steady_clock::now() + std::chrono::milliseconds(3);
            while (std::chrono::steady_clock::now() < end) {
               wrong += one.function(rti.id) == one.expected ? 0 : 1;
            }
            return std::string();
         };
         busy.during = [&](std::string const& request) {
            if (alternative(request) == initiateFederateSave) {
               saving.set();
               return std::string();
            }
            begun.wait();
            std::this_thread::sleep_for(std::chrono::microseconds(500 + 40 * round));
            mrti_ambassador_free(id);
            early += polling->inProgress() ? 1 : 0;
            over.set();
            return std::string();
         };
         REQUIRE(rti.connect(MRTI_IMMEDIATE, busy) == "");
         REQUIRE(rti.join("one", "Saved") == "");
         if (one.function == disable) {
            REQUIRE(rti.push(initiateFederateSave, field(1, "label")) == "");
            REQUIRE(saving.wait());
         }
         REQUIRE(Rti(id).connect(MRTI_IMMEDIATE, *polling) == "");
         REQUIRE(rti.push(announceSynchronizationPoint, field(1, "point")) == "");
         REQUIRE(Rti(id).push(federationSaved) == "");
         std::thread contender([&] {
            while (one.contended && !stop) {
               one.function(rti.id);
            }
         });
         require(over.wait(), "a free without a circle");
         require(eventually([&] { return !polling->inProgress(); }), "the callback that polls");
         stop = true;
         contender.join();
      }
      CHECK(early == 0);
      CHECK(wrong == 0);
   }
}

TEST_CASE("a Connect that is refused at once closes no circle")
{
   int early = 0;
   int wrong = 0;
   for (int round = 0; round < 40; ++round) {
      Signal begun;
      Signal over;
      Receiver never;
      std::unique_ptr<Receiver> polling(new Receiver);
      Receiver busy;
      Ambassador rti(newMock());
      int64_t const id = newMock();
      polling->during = [&](std::string const&) {
         begun.set();
         auto const end = std::chrono::steady_clock::now() + std::chrono::milliseconds(3);
         while (std::chrono::steady_clock::now() < end) {
            wrong += Rti(rti.id).connect(MRTI_IMMEDIATE, never) == "AlreadyConnected" ? 0 : 1;
         }
         return std::string();
      };
      busy.during = [&](std::string const&) {
         begun.wait();
         std::this_thread::sleep_for(std::chrono::microseconds(500 + 40 * round));
         mrti_ambassador_free(id);
         early += polling->inProgress() ? 1 : 0;
         over.set();
         return std::string();
      };
      REQUIRE(rti.connect(MRTI_IMMEDIATE, busy) == "");
      REQUIRE(Rti(id).connect(MRTI_IMMEDIATE, *polling) == "");
      REQUIRE(rti.push(federationSaved) == "");
      REQUIRE(Rti(id).push(federationSaved) == "");
      require(over.wait(), "a free without a circle");
      require(eventually([&] { return !polling->inProgress(); }), "the callback that polls");
      CHECK(never.count() == 0);
   }
   CHECK(early == 0);
   CHECK(wrong == 0);
}

TEST_CASE("a Connect or an end that is done with the last callback closes no circle while the receiver goes")
{
   // The callback of `rti` connects or ends `other`, and a callback of the next connection of `other` ends `rti`
   // meanwhile: it waits for the callback of `rti`, which waits for no callback of `other` any more.
   struct Case
   {
      char const* what;
      // The connection of `other` before: none, or one that was lost, or one the callback of `rti` closes.
      bool connected;
      bool lost;
   };
   for (Case const& one : {Case{"a first Connect", false, false}, Case{"Connect after a loss", true, true},
                           Case{"close, then Connect", true, false}}) {
      for (auto const& ending : waiting) {
         std::string const what = std::string(one.what) + ", " + ending.first;
         CAPTURE(what);
         bool const closes = one.connected && !one.lost;
         Signal going;
         Signal begun;
         Signal ended;
         std::atomic<bool> inCallback{false};
         std::atomic<bool> waited{false};
         std::string outcome = "not done";
         Buffer failure;
         Receiver receiver;
         Receiver old;
         Receiver next;
         Ambassador rti(newMock());
         Ambassador other(newMock());
         receiver.during = [&](std::string const&) {
            inCallback = true;
            // An object of its own: the thread of the test uses `other` meanwhile.
            Rti here(other.id);
            outcome = closes ? here.close() : here.connect(MRTI_IMMEDIATE, next);
            grace();
            inCallback = false;
            return std::string();
         };
         old.atRelease = [&] {
            going.set();
            if (one.lost) {
               // A client may let the callbacks of the next connection begin before this.
               begun.wait(std::chrono::milliseconds(200));
            }
            grace();
         };
         next.during = [&](std::string const&) {
            begun.set();
            ending.second(rti.id);
            waited = !inCallback;
            ended.set();
            return std::string();
         };
         REQUIRE(rti.connect(MRTI_IMMEDIATE, receiver) == "");
         if (one.connected) {
            REQUIRE(other.connect(MRTI_IMMEDIATE, old) == "");
         }
         if (one.lost) {
            REQUIRE(mrti_mock_lose_connection(other.id, lend("cut"), failure) == MRTI_OK);
            // The Connection Lost.
            REQUIRE(old.waitFor(1));
            REQUIRE(eventually([&] { return !old.inProgress(); }));
            REQUIRE(other.state() == 0);
         }
         if (!one.connected) {
            REQUIRE(other.push(federationSaved) == "");
         }
         if (one.lost) {
            REQUIRE(mrti_mock_renew(other.id, failure) == MRTI_OK);
         }
         REQUIRE(rti.push(federationSaved) == "");
         if (one.connected) {
            REQUIRE(going.wait());
            if (closes) {
               REQUIRE(mrti_mock_renew(other.id, failure) == MRTI_OK);
               REQUIRE(other.connect(MRTI_IMMEDIATE, next) == "");
            }
            REQUIRE(other.push(federationSaved) == "");
         }
         require(ended.wait(), "an end without a circle");
         require(eventually([&] { return !receiver.inProgress() && !next.inProgress(); }), "a callback");
         CHECK(outcome == "");
         CHECK(waited);
         CHECK(old.released() == (one.connected ? 1 : 0));
      }
   }
}

TEST_CASE("a circle is seen when the ambassador in it has connected again meanwhile")
{
   // The callbacks of `one` and `two` disable each other's, while a third thread ends the connection of `one` and
   // makes the next one again and again. Every callback returns.
   Embedded const embedded;
   std::atomic<bool> stop{false};
   // In some rounds nobody disables the callbacks of `one`.
   std::atomic<bool> alone{false};
   std::atomic<int> disabling{0};
   Receiver first;
   Receiver second;
   Ambassador one(embedded.ambassador());
   Ambassador two(embedded.ambassador());
   first.during = [&](std::string const&) { return disable(two.id); };
   second.during = [&](std::string const&) {
      ++disabling;
      std::string const outcome = alone ? std::string() : disable(one.id);
      --disabling;
      return outcome;
   };
   REQUIRE(two.connect(MRTI_IMMEDIATE, second) == "");
   std::atomic<int> rounds{0};
   std::thread busy([&] {
      Rti rti(two.id);
      while (!stop) {
         enable(two.id);
         rti.call(listFederationExecutions);
         keepBusy(std::chrono::microseconds(20));
      }
   });
   std::thread again([&] {
      Rti rti(one.id);
      while (!stop) {
         // What was done to a connection is over with it: the callback of the next one comes, unless its callbacks
         // are disabled in their turn, which chance may have happen to all the others.
         alone = rounds % 10 == 0;
         if (alone) {
            require(eventually([&] { return disabling == 0; }), "a Disable Callbacks of the round before");
         }
         size_t const before = first.count();
         rti.connect(MRTI_IMMEDIATE, first);
         rti.call(listFederationExecutions);
         if (alone) {
            require(first.waitFor(before + 1), "the callback of a connection whose callbacks nobody disables");
         } else {
            keepBusy(std::chrono::microseconds(rounds % 50));
         }
         rti.close();
         ++rounds;
      }
   });
   auto const end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
   while (std::chrono::steady_clock::now() < end) {
      int const before = rounds;
      require(eventually([&] { return rounds > before; }),
              "a circle through a new connection, or the callback of one whose callbacks nobody disables");
   }
   stop = true;
   busy.join();
   again.join();
   CHECK(first.count() > 0);
   CHECK(second.count() > 0);
}

TEST_CASE("callbacks enabled last stay enabled")
{
   // In a circle the callback in progress of `one` is left to disable the callbacks: not after the thread that
   // called has enabled them again.
   Embedded const embedded;
   std::atomic<int> phase{0};
   std::atomic<bool> circle{false};
   Receiver first;
   Receiver second;
   Ambassador one(embedded.ambassador());
   Ambassador two(embedded.ambassador());
   auto const spin = [](int turns) {
      for (int volatile i = 0; i < turns; i = i + 1) {
      }
   };
   first.during = [&](std::string const&) {
      if (circle) {
         phase = 1;
         disable(two.id);
      }
      return std::string();
   };
   second.during = [&](std::string const&) {
      if (circle) {
         auto const end = std::chrono::steady_clock::now() + patience;
         while (phase < 1) {
            require(std::chrono::steady_clock::now() < end, "the two callbacks of a circle do not both begin");
         }
         spin(3000);
         disable(one.id);
         phase = 2;
      }
      return std::string();
   };
   REQUIRE(one.connect(MRTI_IMMEDIATE, first) == "");
   REQUIRE(two.connect(MRTI_IMMEDIATE, second) == "");
   size_t firstCount = 0;
   size_t secondCount = 0;
   for (int round = 0; round < 3000; ++round) {
      // The last callbacks of the round before have read `circle`.
      require(eventually([&] { return !first.inProgress() && !second.inProgress(); }), "a callback does not end");
      phase = 0;
      circle = true;
      two.call(listFederationExecutions);
      REQUIRE(second.waitFor(++secondCount));
      one.call(listFederationExecutions);
      REQUIRE(first.waitFor(++firstCount));
      require(eventually([&] { return phase == 2; }), "a circle of two that disable");
      spin(round % 4000);
      enable(one.id);
      circle = false;
      one.call(listFederationExecutions);
      REQUIRE_MESSAGE(first.waitFor(++firstCount), "round " << round);
      // What was left to the callback of `two` is done once that callback has returned.
      require(eventually([&] { return !second.inProgress(); }), "a callback does not return");
      std::this_thread::sleep_for(std::chrono::microseconds(200));
      enable(two.id);
      two.call(listFederationExecutions);
      REQUIRE(second.waitFor(++secondCount));
   }
}

TEST_CASE("ambassadors that end each other at any time leave nothing behind")
{
   Embedded const embedded;
   int64_t const before = mrti_live_ambassadors();
   for (int round = 0; round < 300; ++round) {
      size_t const size = 2 + static_cast<size_t>(round % 3);
      // On the heap and destroyed at once: a late callback would use what is gone.
      std::vector<std::unique_ptr<Receiver>> receivers;
      std::vector<int64_t> ids;
      for (size_t i = 0; i < size; ++i) {
         receivers.emplace_back(new Receiver);
         ids.push_back(embedded.ambassador());
      }
      std::atomic<size_t> done{0};
      for (size_t i = 0; i < size; ++i) {
         auto first = std::make_shared<std::atomic<bool>>(true);
         receivers[i]->during = [&, first, i, round](std::string const&) {
            if (first->exchange(false)) {
               waiting[(static_cast<size_t>(round) + i) % waiting.size()].second(ids[(i + 1) % size]);
               ++done;
            }
            return std::string();
         };
         REQUIRE(Rti(ids[i]).connect(MRTI_IMMEDIATE, *receivers[i]) == "");
      }
      std::vector<std::thread> callers;
      for (int64_t const id : ids) {
         callers.emplace_back([id] {
            Rti(id).call(listFederationExecutions);
            Rti(id).call(listFederationExecutions);
         });
      }
      for (std::thread& caller : callers) {
         caller.join();
      }
      // An ambassador that was ended before its first callback takes no part.
      for (size_t i = 0; i < size; ++i) {
         mrti_ambassador_free(ids[i]);
         require(eventually([&] { return receivers[i]->released() == 1; }), "a context is not released");
         CHECK_FALSE(receivers[i]->afterRelease());
      }
      CHECK(done <= size);
   }
   CHECK(mrti_live_ambassadors() == before);
}
