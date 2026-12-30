// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The DLL of a federate that keeps its RTI ambassador in a static object, for unload_program: FreeLibrary destroys
// it.

#include "core/unload_library.h"

#define NOMINMAX
#include <windows.h>

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <sstream>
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

   // The value of the interaction. Large enough to be lent to the callback: a small one is copied, and would be there
   // whatever became of the octets of the core.
   std::string const VALUE = [] {
      std::string octets(8192, '\0');
      for (std::size_t i = 0; i < octets.size(); ++i) {
         octets[i] = static_cast<char>(i * 7 + i / 256);
      }
      return octets;
   }();

   class Federate : public NullFederateAmbassador
   {
   public:
      std::atomic<int> callbacks{0};
      // How long a callback takes, and where it says that it is over.
      std::atomic<int> milliseconds{0};
      std::atomic<std::atomic<int>*> over{nullptr};

      void reportFederationExecutions(FederationExecutionInformationVector const&) override
      {
         work();
      }

      using NullFederateAmbassador::receiveInteraction;
      void receiveInteraction(InteractionClassHandle const&, ParameterHandleValueMap const& values,
                              VariableLengthData const&, TransportationTypeHandle const&, FederateHandle const&,
                              RegionHandleSet const*) override
      {
         work();
         // Still there, however long it took.
         VariableLengthData const& value = values.begin()->second;
         if (std::string(static_cast<char const*>(value.data()), value.size()) != VALUE) {
            std::cerr << "the interaction has lost its value during the callback" << std::endl;
            std::abort();
         }
      }

   private:
      void work()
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

   RtiConfiguration at(std::string const& address)
   {
      return RtiConfiguration::createConfiguration().withRtiAddress(wide(address));
   }

   std::unique_ptr<RTIambassador> newAmbassador(std::string const& address)
   {
      return address == "own" ? embedded->createRTIambassador() : RTIambassadorFactory().createRTIambassador();
   }

   void connect(RTIambassador& ambassador, FederateAmbassador& receiver, std::string const& address,
                CallbackModel model)
   {
      if (address == "own") {
         ambassador.connect(receiver, model);
      } else {
         ambassador.connect(receiver, model, at(address));
      }
   }

   // The ambassador is made the first time.
   void connect(std::string const& address, std::string const& model)
   {
      if (rti == nullptr) {
         if (address == "own") {
            embedded.reset(new microrti::EmbeddedRti);
         }
         rti = newAmbassador(address);
      }
      connect(*rti, federate, address, model == "evoked" ? HLA_EVOKED : HLA_IMMEDIATE);
   }

   std::string setting(char const* name)
   {
      char value[100] = "";
      return std::string(value, GetEnvironmentVariableA(name, value, sizeof value));
   }

   // Constructed by LoadLibrary and destroyed by FreeLibrary, before the ambassador.
   struct Early
   {
      std::string did;
      bool connected = false;
      void (*atEnd)() = nullptr;

      Early()
      {
         std::istringstream steps(setting(UNLOAD_EARLY));
         std::string step;
         try {
            while (std::getline(steps, step, ',')) {
               if (step.find("connect") != std::string::npos) {
                  connect(setting(UNLOAD_ADDRESS), setting(UNLOAD_MODEL));
                  connected = true;
               } else {
                  microrti::closeConnection(*rti);
                  connected = false;
               }
               did += (did.empty() ? "" : ",") + step;
            }
         } catch (Exception const& error) {
            did += did.empty() ? "" : ",";
            for (wchar_t const letter : error.name()) {
               did += static_cast<char>(letter);
            }
         }
      }

      ~Early()
      {
         if (atEnd != nullptr) {
            atEnd();
         }
      }
   } early;

   std::chrono::steady_clock::time_point soon()
   {
      return std::chrono::steady_clock::now() + std::chrono::seconds(30);
   }
}

char const* unloadEarly()
{
   return early.did.c_str();
}

bool unloadKeep(char const* address, char const* model, char const* federation)
{
   return tried("unloadKeep", [=] {
      if (!early.connected) {
         connect(address, model);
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

bool unloadDisconnect()
{
   return tried("unloadDisconnect", [] {
      rti->disconnect();
      return true;
   });
}

bool unloadResign()
{
   return tried("unloadResign", [] {
      rti->resignFederationExecution(NO_ACTION);
      return true;
   });
}

void unloadAtEnd(void (*action)())
{
   early.atEnd = action;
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

bool unloadReceiving(char const* address, char const* federation, int milliseconds, std::atomic<int>* over)
{
   return tried("unloadReceiving", [=] {
      InteractionClassHandle const hail = rti->getInteractionClassHandle(L"Hail");
      rti->subscribeInteractionClass(hail);
      federate.milliseconds = milliseconds;
      federate.over = over;
      int const before = federate.callbacks;
      NullFederateAmbassador nobody;
      std::unique_ptr<RTIambassador> const sender = newAmbassador(address);
      connect(*sender, nobody, address, HLA_EVOKED);
      sender->joinFederationExecution(L"sender", L"type", wide(federation));
      sender->publishInteractionClass(hail);
      ParameterHandleValueMap values;
      values[sender->getParameterHandle(hail, L"Sender")] = VariableLengthData(VALUE.data(), VALUE.size());
      sender->sendInteraction(hail, values, VariableLengthData());
      sender->resignFederationExecution(NO_ACTION);
      sender->disconnect();
      auto const deadline = soon();
      while (federate.callbacks == before && std::chrono::steady_clock::now() < deadline) {
         std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
      return federate.callbacks > before;
   });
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
