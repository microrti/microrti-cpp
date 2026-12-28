// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// A chat room on an HLA 4 federation execution: the smallest useful federate, with the standard API only.
//
// Every line read from the standard input is sent as an interaction of class Communication; the lines of the
// other participants are printed as `<name> text`. Each participant registers one object instance of class
// Participant, so that the others see `* name joined` and `* name left`. The federation execution is created
// when it does not exist and destroyed by the last participant who leaves. Leave with the end of the input.
//
//    chat --name alice --rti tcp://127.0.0.1:15164
//
// The same room is open to the `chat` federates of MicroRTI in other languages: they share the FOM module
// Chat.xml. The input and the output are UTF-8.

#include <codecvt>
#include <cstdlib>
#include <deque>
#include <iostream>
#include <locale>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <type_traits>

#include <RTI/NullFederateAmbassador.h>
#include <RTI/RTI1516.h>
#include <RTI/encoding/BasicDataElements.h>

using namespace rti1516_2025;

namespace
{
   // The strings of the API are wide: UTF-16 where a wchar_t has 16 bits (Windows), UTF-32 elsewhere.
   typedef std::conditional<sizeof(wchar_t) == 2, std::codecvt_utf8_utf16<wchar_t>,
                            std::codecvt_utf8<wchar_t>>::type Utf8;

   std::wstring wide(std::string const& text)
   {
      return std::wstring_convert<Utf8>("(not UTF-8)", L"(not UTF-8)").from_bytes(text);
   }

   std::string narrow(std::wstring const& text)
   {
      return std::wstring_convert<Utf8>("(not Unicode)", L"(not Unicode)").to_bytes(text);
   }

   // The lines of the standard input, read on a thread of their own. The thread may outlive the federate, blocked
   // on an input nobody ends: it shares what it writes to.
   class InputLines
   {
   public:
      InputLines() : _shared(std::make_shared<Shared>())
      {
         std::shared_ptr<Shared> const shared = _shared;
         std::thread([shared] {
            std::string line;
            while (std::getline(std::cin, line)) {
               if (!line.empty() && line.back() == '\r') {
                  line.pop_back();
               }
               std::lock_guard<std::mutex> const lock(shared->mutex);
               shared->lines.push_back(line);
            }
            std::lock_guard<std::mutex> const lock(shared->mutex);
            shared->ended = true;
         }).detach();
      }

      // The next line, if there is one.
      bool next(std::string& line)
      {
         std::lock_guard<std::mutex> const lock(_shared->mutex);
         if (_shared->lines.empty()) {
            return false;
         }
         line = _shared->lines.front();
         _shared->lines.pop_front();
         return true;
      }

      // The input ended, and every line of it was taken.
      bool ended() const
      {
         std::lock_guard<std::mutex> const lock(_shared->mutex);
         return _shared->ended && _shared->lines.empty();
      }

   private:
      struct Shared
      {
         std::mutex mutex;
         std::deque<std::string> lines;
         bool ended = false;
      };
      std::shared_ptr<Shared> const _shared;
   };

   class Chat : public NullFederateAmbassador
   {
   public:
      explicit Chat(std::wstring const& name) : _name(name), _rti(RTIambassadorFactory().createRTIambassador()) {}

      void run(std::string const& address, std::wstring const& federation, std::wstring const& fom)
      {
         _rti->connect(*this, HLA_EVOKED, RtiConfiguration::createConfiguration().withRtiAddress(wide(address)));
         try {
            _rti->createFederationExecution(federation, fom);
         } catch (FederationExecutionAlreadyExists const&) {
            // Somebody is in the room already.
         }
         _rti->joinFederationExecution(_name, L"chat", federation);

         ObjectClassHandle const participant = _rti->getObjectClassHandle(L"Participant");
         _nameAttribute = _rti->getAttributeHandle(participant, L"Name");
         InteractionClassHandle const communication = _rti->getInteractionClassHandle(L"Communication");
         _sender = _rti->getParameterHandle(communication, L"Sender");
         _message = _rti->getParameterHandle(communication, L"Message");
         AttributeHandleSet const attributes = {_nameAttribute};
         _rti->publishObjectClassAttributes(participant, attributes);
         _rti->publishInteractionClass(communication);

         // The object is named after the participant when the name is free: whoever joins later learns who is in
         // the room from Discover Object Instance alone.
         _rti->reserveObjectInstanceName(_name);
         while (_reservation == PENDING && !_lost) {
            _rti->evokeCallback(0.1);
         }
         _me = _reservation == SUCCEEDED ? _rti->registerObjectInstance(participant, _name)
                                         : _rti->registerObjectInstance(participant);
         tellMyName();
         // Listening starts with the interactions, so that whoever is announced below can be heard already.
         _rti->subscribeInteractionClass(communication);
         _rti->subscribeObjectClassAttributes(participant, attributes);
         say("* " + narrow(_name) + " joined " + narrow(federation) + " at " + address +
             "; type a line to say it, end the input to leave");

         InputLines input;
         while (!_lost && !input.ended()) {
            std::string line;
            while (input.next(line)) {
               ParameterHandleValueMap said;
               said[_sender] = HLAunicodeString(_name).encode();
               said[_message] = HLAunicodeString(wide(line)).encode();
               _rti->sendInteraction(communication, said, VariableLengthData());
            }
            // The callbacks below run here, on this thread.
            _rti->evokeMultipleCallbacks(0.02, 0.1);
         }
         if (_lost) {
            return;
         }
         _rti->deleteObjectInstance(_me, VariableLengthData());
         _rti->resignFederationExecution(CANCEL_THEN_DELETE_THEN_DIVEST);
         std::string closed;
         try {
            _rti->destroyFederationExecution(federation);
            closed = " and closed the room";
         } catch (FederatesCurrentlyJoined const&) {
            // Others are still talking.
         } catch (FederationExecutionDoesNotExist const&) {
            // One who left at the same moment closed the room first.
         }
         _rti->disconnect();
         say("* left " + narrow(federation) + closed);
      }

      // ---- The callbacks of the RTI ----

      void objectInstanceNameReservationSucceeded(std::wstring const&) override
      {
         _reservation = SUCCEEDED;
      }

      void objectInstanceNameReservationFailed(std::wstring const&) override
      {
         _reservation = FAILED;
      }

      void discoverObjectInstance(ObjectInstanceHandle const& objectInstance, ObjectClassHandle const&,
                                  std::wstring const& objectInstanceName, FederateHandle const&) override
      {
         say("* " + narrow(objectInstanceName) + " joined");
         _room[objectInstance] = objectInstanceName;
      }

      void reflectAttributeValues(ObjectInstanceHandle const& objectInstance,
                                  AttributeHandleValueMap const& attributeValues, VariableLengthData const&,
                                  TransportationTypeHandle const&, FederateHandle const&,
                                  RegionHandleSet const*) override
      {
         // A participant whose object could not be named after it tells its name here.
         auto const known = _room.find(objectInstance);
         if (known != _room.end() && attributeValues.count(_nameAttribute) != 0) {
            std::wstring const told = decode(attributeValues, _nameAttribute);
            if (known->second != told) {
               say("* " + narrow(known->second) + " is " + narrow(told));
               known->second = told;
            }
         }
      }

      void receiveInteraction(InteractionClassHandle const&, ParameterHandleValueMap const& parameterValues,
                              VariableLengthData const&, TransportationTypeHandle const&, FederateHandle const&,
                              RegionHandleSet const*) override
      {
         say("<" + narrow(decode(parameterValues, _sender)) + "> " + narrow(decode(parameterValues, _message)));
      }

      void removeObjectInstance(ObjectInstanceHandle const& objectInstance, VariableLengthData const&,
                                FederateHandle const&) override
      {
         auto const gone = _room.find(objectInstance);
         if (gone != _room.end()) {
            say("* " + narrow(gone->second) + " left");
            _room.erase(gone);
         }
      }

      void provideAttributeValueUpdate(ObjectInstanceHandle const& objectInstance, AttributeHandleSet const&,
                                       VariableLengthData const&) override
      {
         if (objectInstance == _me) {
            tellMyName();
         }
      }

      void connectionLost(std::wstring const& faultDescription) override
      {
         std::cerr << "* the connection to the RTI is lost: " << narrow(faultDescription) << std::endl;
         _lost = true;
      }

   private:
      static void say(std::string const& line)
      {
         std::cout << line << std::endl;
      }

      void tellMyName()
      {
         AttributeHandleValueMap myName;
         myName[_nameAttribute] = HLAunicodeString(_name).encode();
         _rti->updateAttributeValues(_me, myName, VariableLengthData());
      }

      // The values are HLAunicodeString (IEEE Std 1516.2-2025). RTI/encoding has the encoding helpers of the
      // standard for every data type of a FOM.
      template <class Handle>
      static std::wstring decode(std::map<Handle, VariableLengthData> const& values, Handle const& handle)
      {
         auto const value = values.find(handle);
         if (value == values.end()) {
            return L"(missing)";
         }
         try {
            HLAunicodeString text;
            text.decode(value->second);
            return text.get();
         } catch (EncoderException const&) {
            return L"(not an HLAunicodeString)";
         }
      }

      enum Reservation
      {
         PENDING,
         SUCCEEDED,
         FAILED
      };

      std::wstring const _name;
      std::map<ObjectInstanceHandle, std::wstring> _room;
      AttributeHandle _nameAttribute;
      ParameterHandle _sender;
      ParameterHandle _message;
      ObjectInstanceHandle _me;
      Reservation _reservation = PENDING;
      bool _lost = false;
      // Last, so that it ends first: no callback comes to a federate ambassador that is being destroyed.
      std::unique_ptr<RTIambassador> const _rti;
   };

   std::string userName()
   {
      for (char const* const variable : {"USER", "USERNAME"}) {
         char const* const name = std::getenv(variable);
         if (name != nullptr && *name != '\0') {
            return name;
         }
      }
      return "someone";
   }
}

int main(int count, char** arguments)
{
   std::map<std::string, std::string> options = {
      {"--rti", "127.0.0.1:15164"}, {"--federation", "Chat"}, {"--name", userName()}, {"--fom", CHAT_FOM}};
   for (int i = 1; i < count; i += 2) {
      if (options.count(arguments[i]) == 0 || i + 1 == count) {
         std::cerr << "usage: chat [--name NAME] [--rti ADDRESS] [--federation NAME] [--fom FILE]" << std::endl;
         return 2;
      }
      options[arguments[i]] = arguments[i + 1];
   }
   try {
      Chat chat(wide(options["--name"]));
      chat.run(options["--rti"], wide(options["--federation"]), wide(options["--fom"]));
   } catch (Exception const& exception) {
      std::cerr << narrow(exception.name()) << ": " << narrow(exception.what()) << std::endl;
      return 1;
   }
   return 0;
}
