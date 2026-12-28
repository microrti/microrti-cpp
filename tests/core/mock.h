// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// An RTI ambassador on a link where the test plays the RTI: it says what each request is answered, sees the
// requests, and sends callbacks.
#pragma once

#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <microrti_core.h>

#include <RTI/FederateAmbassador.h>
#include <RTI/RTIambassador.h>

#include "core/ambassador.h"
#include "core/failure.h"
#include "core/schema.h"

namespace tests
{
   using namespace rti1516_2025;

   class Mock
   {
   public:
      Mock();

      RTIambassador& rti()
      {
         return *_rti;
      }
      std::int64_t id() const
      {
         return _id;
      }
      // Ends the connection without Disconnect.
      void close();
      // Ends the ambassador; the numbers of the scripted link go with it.
      void release()
      {
         _rti.reset();
      }

      void connect(FederateAmbassador& federate, CallbackModel model = HLA_EVOKED);
      // Joins a federation execution with this logical time implementation, and forgets the requests so far.
      FederateHandle join(std::wstring const& timeName = L"HLAinteger64Time");

      // Answers the next request without one yet: with the message `type`, an alternative of CallResponse...
      void reply(std::string const& type, std::string const& content);
      void replyOctets(std::string const& callResponse);
      // ... or with an exception.
      void replyException(std::string const& name, std::string const& details);

      // ... or not at all: the call waits for the end of the connection.
      void replyNothing();

      void callback(std::string const& type, std::string const& content);
      void callbackOctets(std::string const& callbackRequest);
      void loseConnection(std::string const& fault);

      struct Request
      {
         std::string type;
         std::string content;
      };
      // The requests since the last time; those of the join and the evokes are among them.
      std::vector<Request> requests();
      // Every callback response so far, as text: "ok", or the name and the details of the failure.
      std::vector<std::string> callbackResponses();

   private:
      std::int64_t _id = 0;
      std::unique_ptr<RTIambassador> _rti;
   };
}
