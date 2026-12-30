// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// A federate process that ends without a word to the server: `exit_program <scenario>` starts a server and
// itself again as that federate, and returns 0 when the federate has left the federation execution with its
// process. It returns 77, for ctest to say "skipped", when there is no server (see Server::binary).

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <memory>
#include <string>
#include <thread>

#ifndef _WIN32
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <RTI/NullFederateAmbassador.h>
#include <RTI/RTI1516.h>
#include <RTI/time/HLAfloat64Interval.h>

#include <MicroRTI/Ambassador.h>

#include "core/system.h"

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

// Two separate questions: with a sanitizer, a header of GCC defines a __has_feature that always says no.
#if defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define TESTS_THREAD_SANITIZER
#endif
#endif
#if defined(__SANITIZE_THREAD__) && !defined(TESTS_THREAD_SANITIZER)
#define TESTS_THREAD_SANITIZER
#endif
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define TESTS_ADDRESS_SANITIZER
#endif
#endif
#if defined(__SANITIZE_ADDRESS__) && !defined(TESTS_ADDRESS_SANITIZER)
#define TESTS_ADDRESS_SANITIZER
#endif
#if defined(TESTS_ADDRESS_SANITIZER) && !defined(_WIN32)
// A process made by `fork` has a copy of what the threads of its parent hold, and not these threads: what they
// alone refer to looks like a leak there. The leaks of the parent are looked for.
static bool madeByFork = false;
extern "C" __attribute__((visibility("default"), used)) int __lsan_is_turned_off()
{
   return madeByFork ? 1 : 0;
}
#endif
#ifdef TESTS_THREAD_SANITIZER
// These processes leave threads behind on purpose. The report of that, inside `exit`, can also block for ever.
extern "C" __attribute__((visibility("default"), used)) char const* __tsan_default_options()
{
   return "report_thread_leaks=0";
}
#endif

using namespace rti1516_2025;

namespace
{
   // The status the federate gives to `exit`: any other is a crash, or a check that failed.
   constexpr int STATUS = 7;
   constexpr int CHECK_FAILED = 8;

   // Long enough for a loaded machine, and far from the ten minutes the server keeps a session.
   constexpr std::chrono::seconds patience{30};

   std::wstring const federation = L"Exit";

   class Federate : public NullFederateAmbassador
   {
   public:
      // Called within the callback.
      std::function<void()> atPoint;

      void announceSynchronizationPoint(std::wstring const&, VariableLengthData const&) override
      {
         if (atPoint) {
            atPoint();
         }
      }
   };

   [[noreturn]] void fail(std::string const& what)
   {
      std::cerr << what << std::endl;
      std::_Exit(CHECK_FAILED);
   }

   void connect(RTIambassador& rti, FederateAmbassador& federate, CallbackModel model, std::wstring const& address)
   {
      rti.connect(federate, model, RtiConfiguration::createConfiguration().withRtiAddress(address));
   }

   // Joined and regulating: as long as it stays, the time of the federation execution does not go on.
   void enter(RTIambassador& rti, FederateAmbassador& federate, CallbackModel model, std::wstring const& address)
   {
      connect(rti, federate, model, address);
      rti.joinFederationExecution(L"leaver", L"test", federation);
      rti.enableTimeRegulation(HLAfloat64Interval(1.0));
   }

   // ---- The federate that leaves ----

   Federate& receiver()
   {
      // Never destroyed: the thread of the callbacks may outlive the static objects.
      static Federate& federate = *new Federate;
      return federate;
   }

   // What a thread that is ending does now: nobody else can tell when it does not end.
   std::atomic<char const*> step{"nothing of the test"};

   // Says so when it takes too long, before the time limit of the test ends the process without a word.
   void watchSteps()
   {
      std::thread([] {
         std::this_thread::sleep_for(2 * patience);
         fail(std::string("the thread does not end: ") + step.load());
      }).detach();
   }

   // A federate that resigns by itself when it is destroyed, with the static objects of the program.
   struct Resigning
   {
      std::unique_ptr<RTIambassador> rti;

      explicit Resigning(std::unique_ptr<RTIambassador> ambassador) : rti(std::move(ambassador))
      {
      }

      ~Resigning()
      {
         if (rti == nullptr) {
            return;
         }
         try {
            step = "Resign Federation Execution";
            rti->resignFederationExecution(NO_ACTION);
            step = "Disconnect";
            rti->disconnect();
            step = "the destructor of the ambassador, after Disconnect";
         } catch (Exception const& error) {
            std::wcerr << L"the destructor of the federate cannot resign: " << error.name() << L": " << error.what()
                       << std::endl;
            std::_Exit(CHECK_FAILED);
         }
      }
   };

   // Destroyed after everything the library registers when it is first used, unless the library is in the
   // program itself on macOS (see src/core/process_end.cpp).
   Resigning late{nullptr};

   // Destroyed with the data of their thread. The library is first used before them: on Linux they are then
   // destroyed after what the library uses for the network, and before what tells the library that its data of the
   // thread is gone.
   thread_local std::unique_ptr<RTIambassador> ofThread;
   thread_local Resigning resigningOfThread{nullptr};

   // Ends its connection, and tries to connect again. Windows lets no other thread begin at that moment.
   struct Closing
   {
      std::unique_ptr<RTIambassador> rti;
      std::wstring address;

      ~Closing()
      {
         if (rti == nullptr) {
            return;
         }
         try {
            step = "closeConnection";
            microrti::closeConnection(*rti);
            step = "a service after closeConnection";
            try {
               rti->getFederateHandle(L"leaver");
               fail("a service without a connection");
            } catch (NotConnected const&) {
            }
            step = "Connect";
#ifdef _WIN32
            try {
               connect(*rti, receiver(), HLA_IMMEDIATE, address);
               fail("a Connect that begins no thread");
            } catch (RTIinternalError const&) {
            }
#else
            connect(*rti, receiver(), HLA_IMMEDIATE, address);
#endif
            step = "the destructor of the ambassador, after Connect";
         } catch (Exception const& error) {
            std::wcerr << error.name() << L": " << error.what() << std::endl;
            fail(std::string("at the end of the thread: ") + step.load());
         }
      }
   };
   thread_local Closing closingOfThread{nullptr, std::wstring()};

#ifndef _WIN32
   // A process that forks another one, which ends by `exit` with the static objects it has a copy of.
   int fork(RTIambassador& rti)
   {
      using Clock = std::chrono::steady_clock;
      Clock::duration quickest = Clock::duration::max();
      // One of them at least does not wait for a loaded machine.
      for (int i = 0; i < 5; ++i) {
         auto const start = Clock::now();
         pid_t const child = ::fork();
         if (child == 0) {
#ifdef TESTS_ADDRESS_SANITIZER
            madeByFork = true;
#endif
            std::exit(STATUS);
         }
         int status = 0;
         pid_t ended = 0;
         while ((ended = ::waitpid(child, &status, WNOHANG)) == 0 && Clock::now() - start < patience) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
         }
         if (ended != child) {
            ::kill(child, SIGKILL);
            fail("the child does not end");
         }
         if (!WIFEXITED(status) || WEXITSTATUS(status) != STATUS) {
            fail("the child ended with another status");
         }
         quickest = std::min(quickest, Clock::now() - start);
      }
      // The child has no connection to end: it does not take the two seconds this may last. The thread sanitizer
      // takes one at the end of a process.
      if (quickest >= std::chrono::seconds(2)) {
         fail("the child waited");
      }
      // The connection of the parent goes on.
      rti.getFederateHandle(L"leaver");
      return STATUS;
   }
#endif

   int leave(std::string const& scenario, std::wstring const& address)
   {
      RTIambassadorFactory factory;
      if (scenario == "static") {
         static Resigning federate(factory.createRTIambassador());
         enter(*federate.rti, receiver(), HLA_IMMEDIATE, address);
         std::exit(STATUS);
      }
      if (scenario == "thread-local") {
         std::unique_ptr<RTIambassador> made = factory.createRTIambassador();
         ofThread = std::move(made);
         enter(*ofThread, receiver(), HLA_IMMEDIATE, address);
         std::exit(STATUS);
      }
      if (scenario == "thread-local-thread" || scenario == "thread-local-resign" ||
          scenario == "thread-local-close" || scenario == "thread-local-stranger" ||
          scenario == "thread-local-connect") {
         watchSteps();
         std::unique_ptr<RTIambassador> given;
         if (scenario == "thread-local-stranger") {
            given = factory.createRTIambassador();
            enter(*given, receiver(), HLA_IMMEDIATE, address);
         } else if (scenario == "thread-local-connect") {
            given = factory.createRTIambassador();
         }
         std::thread([&] {
            // In these two, the first thing this thread asks of the library comes when it ends.
            if (scenario == "thread-local-connect") {
               closingOfThread.address = address;
               closingOfThread.rti = std::move(given);
               return;
            }
            if (given != nullptr) {
               ofThread = std::move(given);
               step = "the destructor of the ambassador, on a thread the library does not know";
               return;
            }
            std::unique_ptr<RTIambassador> made = factory.createRTIambassador();
            closingOfThread.address = address;
            std::unique_ptr<RTIambassador>& kept = scenario == "thread-local-resign"  ? resigningOfThread.rti
                                                   : scenario == "thread-local-close" ? closingOfThread.rti
                                                                                      : ofThread;
            kept = std::move(made);
            enter(*kept, receiver(), HLA_IMMEDIATE, address);
            step = "the destructor of the ambassador";
         }).join();
         step = "nothing: it has ended";
         // Gone with its thread, not with the process.
         std::unique_ptr<RTIambassador> const next = factory.createRTIambassador();
         auto const end = std::chrono::steady_clock::now() + patience;
         while (std::chrono::steady_clock::now() < end) {
            try {
               enter(*next, receiver(), HLA_IMMEDIATE, address);
               return STATUS;
            } catch (FederateNameAlreadyInUse const&) {
               next->disconnect();
               std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
         }
         fail("the federate of the thread is still joined");
      }
#ifndef _WIN32
      if (scenario == "fork") {
         // The child destroys one, whose thread it does not have, and calls services of the other.
         static std::unique_ptr<RTIambassador> const destroyed = factory.createRTIambassador();
         connect(*destroyed, receiver(), HLA_IMMEDIATE, address);
         static pid_t const parent = ::getpid();
         static struct AtTheEnd
         {
            RTIambassador* rti = nullptr;

            ~AtTheEnd()
            {
               if (::getpid() != parent) {
                  try {
                     rti->resignFederationExecution(NO_ACTION);
                     fail("the child resigned the federate of its parent");
                  } catch (RTIinternalError const&) {
                  }
                  try {
                     rti->getFederateHandle(L"leaver");
                     fail("the child has the connection of its parent");
                  } catch (RTIinternalError const&) {
                  }
               }
            }
         } resigns;
         static RTIambassador* const shared = factory.createRTIambassador().release();
         resigns.rti = shared;
         enter(*shared, receiver(), HLA_EVOKED, address);
         return fork(*shared);
      }
#endif
      std::unique_ptr<RTIambassador> const rti = factory.createRTIambassador();
      if (scenario == "namespace") {
         late.rti = factory.createRTIambassador();
         enter(*late.rti, receiver(), HLA_EVOKED, address);
         return STATUS;
      }
#ifdef _WIN32
      if (scenario == "namespace-plug-in") {
         // With static libraries, this DLL has a copy of them of its own, initialized after those static objects.
         if (LoadLibraryA(MICRORTI_TEST_PLUG_IN) == nullptr) {
            fail("the DLL cannot be loaded");
         }
         late.rti = factory.createRTIambassador();
         enter(*late.rti, receiver(), HLA_EVOKED, address);
         return STATUS;
      }
#endif
      if (scenario == "local") {
         enter(*rti, receiver(), HLA_EVOKED, address);
         std::exit(STATUS);
      }
      if (scenario == "leaked") {
         // Nobody destroys it. A leak detector finds it here.
         static RTIambassador* const forgotten = factory.createRTIambassador().release();
         enter(*forgotten, receiver(), HLA_IMMEDIATE, address);
         return STATUS;
      }
      if (scenario == "callback-evoked" || scenario == "callback-immediate") {
         CallbackModel const model = scenario == "callback-evoked" ? HLA_EVOKED : HLA_IMMEDIATE;
         receiver().atPoint = [] { std::exit(STATUS); };
         enter(*rti, receiver(), model, address);
         rti->registerFederationSynchronizationPoint(L"point", VariableLengthData());
         if (model == HLA_EVOKED) {
            rti->evokeMultipleCallbacks(60.0, 60.0);
         }
         std::this_thread::sleep_for(patience);
         fail("the callback did not come");
      }
      if (scenario == "threads") {
         // They catch nothing: an exception there would end the process with another status.
         enter(*rti, receiver(), HLA_EVOKED, address);
         static std::atomic<int> calls{0};
         RTIambassador* const shared = rti.get();
         std::thread([shared] {
            for (;;) {
               shared->getFederateHandle(L"leaver");
               ++calls;
            }
         }).detach();
         std::thread([shared] {
            for (;;) {
               shared->evokeMultipleCallbacks(0.001, 0.001);
               ++calls;
            }
         }).detach();
         while (calls < 20) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
         }
         std::exit(STATUS);
      }
      fail("unknown scenario " + scenario);
   }

   // ---- The one that stays ----

   int run(std::string const& program, std::string const& scenario, std::wstring const& address)
   {
      std::string command = "\"" + program + "\" " + scenario + " ";
      for (wchar_t const letter : address) {
         command += static_cast<char>(letter);
      }
#ifdef _WIN32
      // The command processor takes the first and the last quote away.
      command = "\"" + command + "\"";
#endif
      int const status = std::system(command.c_str());
#ifdef _WIN32
      return status;
#else
      return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
   }

   bool isMember(RTIambassador& rti)
   {
      try {
         rti.getFederateHandle(L"leaver");
         return true;
      } catch (NameNotFound const&) {
         return false;
      }
   }

   int watch(std::string const& program, std::string const& scenario)
   {
      if (tests::Server::binary().empty()) {
         std::cerr << "skipped: no microrti server; set MICRORTI_BIN or build ../microrti" << std::endl;
         return 77;
      }
      tests::Server const server({"tcp"});
      std::wstring const address = server.address("tcp");
      Federate federate;
      std::unique_ptr<RTIambassador> const rti = RTIambassadorFactory().createRTIambassador();
      connect(*rti, federate, HLA_EVOKED, address);
      std::string const fom = std::string(MICRORTI_TEST_FOMS) + "/Fleet.xml";
      rti->createFederationExecution(federation, std::wstring(fom.begin(), fom.end()));
      rti->joinFederationExecution(L"watcher", L"test", federation);

      auto const start = std::chrono::steady_clock::now();
      int const status = run(program, scenario, address);
      auto const ended = std::chrono::steady_clock::now();
      if (status != STATUS) {
         std::cerr << "the federate ended with the status " << status << std::endl;
         return 1;
      }
      while (isMember(*rti)) {
         if (std::chrono::steady_clock::now() - ended > patience) {
            std::cerr << "the federate is still joined after its process" << std::endl;
            return 1;
         }
         std::this_thread::sleep_for(std::chrono::milliseconds(5));
      }
      using Milliseconds = std::chrono::milliseconds;
      std::cerr << "the process lasted " << std::chrono::duration_cast<Milliseconds>(ended - start).count()
                << " ms; its federate left within "
                << std::chrono::duration_cast<Milliseconds>(std::chrono::steady_clock::now() - ended).count()
                << " ms of its end" << std::endl;
      rti->resignFederationExecution(NO_ACTION);
      rti->destroyFederationExecution(federation);
      rti->disconnect();
      return 0;
   }
}

int main(int count, char** arguments)
{
   try {
      if (count == 3) {
         std::string const address = arguments[2];
         return leave(arguments[1], std::wstring(address.begin(), address.end()));
      }
      if (count == 2) {
         return watch(arguments[0], arguments[1]);
      }
      std::cerr << "usage: exit_program <scenario>" << std::endl;
   } catch (Exception const& error) {
      std::wcerr << error.name() << L": " << error.what() << std::endl;
   } catch (std::exception const& error) {
      std::cerr << error.what() << std::endl;
   }
   return CHECK_FAILED;
}
