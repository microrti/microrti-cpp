// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "core/mock.h"

#include "doctest.h"
#include "foundation/text.h"

// The exceptions of the API are no std::exception: a test that ends with one tells its name.
REGISTER_EXCEPTION_TRANSLATOR(rti1516_2025::Exception const& exception)
{
   return microrti::internal::toUtf8(exception.name() + L": " + exception.what()).c_str();
}

namespace tests
{
   using namespace microrti::internal;

   namespace
   {
      std::vector<std::string> frames(CoreBuffer const& buffer)
      {
         std::vector<std::string> all;
         Octets const octets = buffer.octets();
         std::size_t at = 0;
         while (at < octets.size) {
            std::size_t length = 0;
            for (int i = 0; i < 4; ++i) {
               length = length << 8 | octets.data[at++];
            }
            all.emplace_back(reinterpret_cast<char const*>(octets.data) + at, length);
            at += length;
         }
         return all;
      }
   }

   Mock::Mock()
   {
      CoreBuffer failure;
      check(mrti_mock_new(&_id, failure.out()), failure);
      _rti.reset(new Ambassador(_id));
   }

   void Mock::connect(FederateAmbassador& federate, CallbackModel model)
   {
      _rti->connect(federate, model);
   }

   FederateHandle Mock::join(std::wstring const& timeName)
   {
      reply("JoinFederationExecutionResponse",
            onTheWire(1, onTheWire(1, onTheWire(1, "federate")) + onTheWire(2, toUtf8(timeName))));
      FederateHandle const federate = _rti->joinFederationExecution(L"type", L"federation");
      requests();
      return federate;
   }

   void Mock::reply(std::string const& type, std::string const& content)
   {
      replyOctets(onTheWire(Schema::get().alternative("CallResponse", type).number, content));
   }

   void Mock::replyOctets(std::string const& callResponse)
   {
      CoreBuffer failure;
      check(mrti_mock_push_reply(_id, lend(callResponse), failure.out()), failure);
   }

   void Mock::replyException(std::string const& name, std::string const& details)
   {
      CoreBuffer failure;
      check(mrti_mock_push_exception(_id, lend(name), lend(details), failure.out()), failure);
   }

   void Mock::replyNothing()
   {
      CoreBuffer failure;
      check(mrti_mock_push_no_reply(_id, failure.out()), failure);
   }

   void Mock::close()
   {
      dynamic_cast<Ambassador&>(*_rti).close();
   }

   void Mock::callback(std::string const& type, std::string const& content)
   {
      callbackOctets(onTheWire(Schema::get().alternative("CallbackRequest", type).number, content));
   }

   void Mock::callbackOctets(std::string const& callbackRequest)
   {
      CoreBuffer failure;
      check(mrti_mock_push_callback(_id, lend(callbackRequest), failure.out()), failure);
   }

   void Mock::loseConnection(std::string const& fault)
   {
      CoreBuffer failure;
      check(mrti_mock_lose_connection(_id, lend(fault), failure.out()), failure);
   }

   std::vector<Mock::Request> Mock::requests()
   {
      CoreBuffer buffer;
      CoreBuffer failure;
      check(mrti_mock_take_requests(_id, buffer.out(), failure.out()), failure);
      std::vector<Request> all;
      for (std::string const& frame : frames(buffer)) {
         WireField const alternative = splitMessage(frame).at(0);
         std::string type = "unknown";
         for (Field const& field : Schema::get().message("CallRequest").fields) {
            if (field.number == alternative.number) {
               type = field.type;
            }
         }
         all.push_back(Request{type, alternative.content});
      }
      return all;
   }

   std::vector<std::string> Mock::callbackResponses()
   {
      CoreBuffer buffer;
      CoreBuffer failure;
      check(mrti_mock_callback_responses(_id, buffer.out(), failure.out()), failure);
      std::vector<std::string> all;
      for (std::string const& frame : frames(buffer)) {
         WireField const alternative = splitMessage(frame).at(0);
         if (alternative.number == 1) {
            all.push_back("ok");
            continue;
         }
         std::string text;
         for (WireField const& part : splitMessage(alternative.content)) {
            text += (text.empty() ? "" : ": ") + part.content;
         }
         all.push_back(text);
      }
      return all;
   }
}
