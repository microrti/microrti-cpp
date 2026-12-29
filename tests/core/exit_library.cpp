// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "core/exit_library.h"

#include <chrono>
#include <cstdlib>
#include <fstream>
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

   std::string narrow(std::wstring const& text)
   {
      std::string result;
      for (wchar_t const letter : text) {
         result += static_cast<char>(letter);
      }
      return result;
   }

   RtiConfiguration at(std::string const& address)
   {
      return RtiConfiguration::createConfiguration().withRtiAddress(wide(address));
   }

   class Federate : public NullFederateAmbassador
   {
   public:
      // The ambassador that is kept, for a callback of another one with the same federate ambassador.
      RTIambassador* waiting = nullptr;

      void reportFederationExecutions(FederationExecutionInformationVector const&) override
      {
         if (waiting == nullptr) {
            return;
         }
         RTIambassador* const second = waiting;
         waiting = nullptr;
         second->listFederationExecutions();
         // For the callback of that one to come and wait for this one.
         std::this_thread::sleep_for(std::chrono::milliseconds(300));
         std::exit(EXIT_LIBRARY_STATUS);
      }
   };

   // Never destroyed: a thread that delivers a callback may outlive the static objects.
   Federate& federate()
   {
      static Federate& federate = *new Federate;
      return federate;
   }

   // Whether Windows has ended the other threads before it destroys the objects of this library.
   constexpr bool ALONE =
#ifdef _WIN32
      true;
#else
      false;
#endif

   struct Kept
   {
      std::unique_ptr<RTIambassador> rti;
      std::unique_ptr<microrti::EmbeddedRti> embedded;
      std::string scenario;
      std::string address;
      std::string report;

      ~Kept()
      {
         if (rti == nullptr) {
            return;
         }
         std::string wrong;
         if (scenario == "services") {
            wrong = services();
         }
         rti.reset();
         embedded.reset();
         std::ofstream(report, std::ios::binary) << (wrong.empty() ? "right" : wrong);
      }

      // What is wrong with the services of a destructor that comes that late.
      std::string services()
      {
         std::string wrong;
         auto const refused = [&wrong](char const* service, auto const& call) {
            try {
               call();
               wrong += std::string(service) + " succeeds\n";
            } catch (RTIinternalError const&) {
            } catch (Exception const& error) {
               wrong += std::string(service) + " raises " + narrow(error.name()) + "\n";
            }
         };
         try {
            if (ALONE) {
               refused("a service", [this] { rti->getFederateHandle(L"leaver"); });
               refused("Evoke Callback", [this] { rti->evokeCallback(3600.0); });
               refused("Evoke Multiple Callbacks", [this] { rti->evokeMultipleCallbacks(3600.0, 3600.0); });
               refused("Enable Callbacks", [this] { rti->enableCallbacks(); });
               refused("Disable Callbacks", [this] { rti->disableCallbacks(); });
               refused("Resign", [this] { rti->resignFederationExecution(NO_ACTION); });
               refused("Join", [this] { rti->joinFederationExecution(L"type", L"Exit"); });
               refused("Disconnect", [this] { rti->disconnect(); });
               refused("Connect", [this] { rti->connect(federate(), HLA_EVOKED, at(address)); });
               refused("isConnected", [this] { microrti::isConnected(*rti); });
               refused("a new RTI ambassador", [] { RTIambassadorFactory().createRTIambassador(); });
               refused("a new embedded RTI", [] { microrti::EmbeddedRti(); });
            } else {
               rti->resignFederationExecution(NO_ACTION);
               rti->disconnect();
            }
            microrti::closeConnection(*rti);
            microrti::setCallbackFailureHandler(nullptr);
         } catch (Exception const& error) {
            wrong += narrow(error.name() + L": " + error.what());
         }
         return wrong;
      }
   };

   Kept kept;
}

bool exitLibraryKeep(char const* scenario, char const* address, char const* model, char const* report)
{
   try {
      std::unique_ptr<RTIambassador> rti = RTIambassadorFactory().createRTIambassador();
      bool const evoked = std::string(model) == "evoked";
      rti->connect(federate(), evoked ? HLA_EVOKED : HLA_IMMEDIATE, at(address));
      rti->createFederationExecution(L"Exit", wide(std::string(MICRORTI_TEST_FOMS) + "/Fleet.xml"));
      rti->joinFederationExecution(L"leaver", L"type", L"Exit");
      kept.scenario = scenario;
      kept.address = address;
      kept.report = report;
      kept.rti = std::move(rti);
      if (kept.scenario == "services") {
         kept.embedded.reset(new microrti::EmbeddedRti);
      }
      if (kept.scenario == "evoking") {
         std::thread([] {
            try {
               kept.rti->evokeMultipleCallbacks(3600.0, 3600.0);
            } catch (Exception const&) {
               // Windows ends the thread while it waits: nobody is left to tell.
            }
         }).detach();
         // For the thread to wait in there.
         std::this_thread::sleep_for(std::chrono::milliseconds(300));
      }
      if (kept.scenario == "callback") {
         RTIambassador* const other = RTIambassadorFactory().createRTIambassador().release();
         other->connect(federate(), HLA_IMMEDIATE, at(address));
         federate().waiting = kept.rti.get();
         other->listFederationExecutions();
         std::this_thread::sleep_for(std::chrono::hours(1));
      }
      return true;
   } catch (Exception const& error) {
      std::wcerr << error.name() << L": " << error.what() << std::endl;
      return false;
   }
}
