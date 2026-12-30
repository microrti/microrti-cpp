// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The DLL of a federate that keeps its RTI ambassador in a static object, for unload_program: FreeLibrary destroys
// it.

#include "core/unload_library.h"

#include <chrono>
#include <iostream>
#include <memory>
#include <string>
#include <thread>

#include <RTI/NullFederateAmbassador.h>
#include <RTI/RTI1516.h>

#include <MicroRTI/Ambassador.h>
#include <MicroRTI/EmbeddedRti.h>

using namespace rti1516_2025;

namespace
{
   std::wstring wide(std::string const& text)
   {
      return std::wstring(text.begin(), text.end());
   }

   class Federate : public NullFederateAmbassador
   {
   public:
      std::atomic<int> callbacks{0};
      // How long a callback takes, and where it says that it is over.
      std::atomic<int> milliseconds{0};
      std::atomic<std::atomic<int>*> over{nullptr};

      void reportFederationExecutions(FederationExecutionInformationVector const&) override
      {
         ++callbacks;
         std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
         if (over != nullptr) {
            ++*over.load();
         }
      }
   };

   // Destroyed in the reverse order: the ambassador, the RTI, what the callbacks use.
   Federate federate;
   std::unique_ptr<microrti::EmbeddedRti> embedded;
   std::unique_ptr<RTIambassador> rti;

   template <class Action>
   bool tried(char const* what, Action const& action)
   {
      try {
         return action();
      } catch (Exception const& error) {
         std::wcerr << what << L": " << error.name() << L": " << error.what() << std::endl;
         return false;
      }
   }

   RtiConfiguration at(char const* address)
   {
      return RtiConfiguration::createConfiguration().withRtiAddress(wide(address));
   }

   std::chrono::steady_clock::time_point soon()
   {
      return std::chrono::steady_clock::now() + std::chrono::seconds(30);
   }
}

bool unloadKeep(char const* address, char const* model, char const* federation)
{
   return tried("unloadKeep", [=] {
      CallbackModel const callbacks = std::string(model) == "evoked" ? HLA_EVOKED : HLA_IMMEDIATE;
      if (std::string(address) == "own") {
         embedded.reset(new microrti::EmbeddedRti);
         rti = embedded->createRTIambassador();
         rti->connect(federate, callbacks);
      } else {
         rti = RTIambassadorFactory().createRTIambassador();
         rti->connect(federate, callbacks, at(address));
      }
      rti->createFederationExecution(wide(federation), wide(std::string(MICRORTI_TEST_FOMS) + "/Fleet.xml"));
      rti->joinFederationExecution(L"leaver", L"type", wide(federation));
      return true;
   });
}

bool unloadClose()
{
   return tried("unloadClose", [] {
      microrti::closeConnection(*rti);
      return true;
   });
}

bool unloadServed()
{
   return tried("unloadServed", [] {
      int const before = federate.callbacks;
      rti->listFederationExecutions();
      auto const deadline = soon();
      while (federate.callbacks == before && std::chrono::steady_clock::now() < deadline) {
         // Nothing in the immediate model, which returns at once.
         rti->evokeCallback(0.001);
         std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
      return federate.callbacks > before;
   });
}

bool unloadBusy(int milliseconds, std::atomic<int>* over)
{
   federate.milliseconds = milliseconds;
   federate.over = over;
   return unloadServed();
}

bool unloadLeft(char const* address, char const* federation)
{
   return tried("unloadLeft", [=] {
      std::unique_ptr<RTIambassador> const other = RTIambassadorFactory().createRTIambassador();
      other->connect(federate, HLA_EVOKED, at(address));
      auto const deadline = soon();
      while (true) {
         try {
            other->destroyFederationExecution(wide(federation));
            other->disconnect();
            return true;
         } catch (FederatesCurrentlyJoined const&) {
            if (std::chrono::steady_clock::now() > deadline) {
               throw;
            }
         }
         std::this_thread::sleep_for(std::chrono::milliseconds(10));
      }
   });
}
