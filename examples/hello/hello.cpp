// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// A first federation: two federates share a federation execution on the RTI inside the process; one sends an
// interaction, the other receives it. Only the standard API is used.

#include <cstdio>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>

#include <RTI/NullFederateAmbassador.h>
#include <RTI/RTI1516.h>

using namespace rti1516_2025;

namespace
{
   char const FOM[] = R"(<?xml version="1.0"?>
<objectModel xmlns="http://standards.ieee.org/IEEE1516-2025">
  <interactions><interactionClass><name>HLAinteractionRoot</name>
    <interactionClass><name>Greeting</name><sharing>PublishSubscribe</sharing>
      <transportation>HLAreliable</transportation><order>Receive</order>
      <parameter><name>Text</name><dataType>HLAopaqueData</dataType></parameter>
    </interactionClass>
  </interactionClass></interactions>
</objectModel>
)";

   // The federate ambassador of the listener: it prints what it receives.
   class Listener : public NullFederateAmbassador
   {
   public:
      ParameterHandle text;
      bool greeted = false;

      void receiveInteraction(InteractionClassHandle const&, ParameterHandleValueMap const& parameterValues,
                              VariableLengthData const&, TransportationTypeHandle const&, FederateHandle const&,
                              RegionHandleSet const*) override
      {
         VariableLengthData const& value = parameterValues.at(text);
         std::string const words(static_cast<char const*>(value.data()), value.size());
         std::cout << "received: " << words << std::endl;
         greeted = true;
      }
   };

   void run()
   {
      // The RTI address "embedded:" names the RTI inside this process; "tcp://host:15164" names a server.
      RtiConfiguration const embedded = RtiConfiguration::createConfiguration().withRtiAddress(L"embedded:");
      // A federate ambassador must live longer than the RTI ambassador it is given to.
      NullFederateAmbassador deaf;
      Listener heard;
      std::unique_ptr<RTIambassador> const speaker = RTIambassadorFactory().createRTIambassador();
      std::unique_ptr<RTIambassador> const listener = RTIambassadorFactory().createRTIambassador();
      speaker->connect(deaf, HLA_EVOKED, embedded);
      listener->connect(heard, HLA_EVOKED, embedded);

      // A FOM module is designated by the path of a file or a URI.
      speaker->createFederationExecution(L"Hello", L"Hello.xml");
      speaker->joinFederationExecution(L"speaker", L"example", L"Hello");
      listener->joinFederationExecution(L"listener", L"example", L"Hello");

      InteractionClassHandle const greeting = speaker->getInteractionClassHandle(L"Greeting");
      ParameterHandle const text = speaker->getParameterHandle(greeting, L"Text");
      heard.text = text;
      speaker->publishInteractionClass(greeting);
      listener->subscribeInteractionClass(greeting);

      std::string const said = "hello, federation";
      ParameterHandleValueMap values;
      values[text] = VariableLengthData(said.data(), said.size());
      speaker->sendInteraction(greeting, values, VariableLengthData());

      // With the callback model HLA_EVOKED, callbacks are delivered here, on this thread.
      while (!heard.greeted) {
         listener->evokeCallback(1.0);
      }

      speaker->resignFederationExecution(NO_ACTION);
      listener->resignFederationExecution(NO_ACTION);
      listener->destroyFederationExecution(L"Hello");
      speaker->disconnect();
      listener->disconnect();
   }
}

int main()
{
   std::ofstream("Hello.xml") << FOM;
   int status = 0;
   try {
      run();
   } catch (Exception const& exception) {
      std::wcerr << exception.name() << L": " << exception.what() << std::endl;
      status = 1;
   }
   std::remove("Hello.xml");
   return status;
}
