// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The C interface of the core for its tests: buffers that release themselves, the Federate Protocol messages
// the tests need, a receiver of callbacks.
#pragma once

#include <microrti_core.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace core
{
   // Long enough for a loaded machine: reached only by a test that fails.
   constexpr std::chrono::seconds patience{60};

   constexpr mrti_bytes nothing{nullptr, 0};

   // Valid as long as `text`.
   inline mrti_bytes lend(std::string const& text)
   {
      return mrti_bytes{reinterpret_cast<uint8_t const*>(text.data()), text.size()};
   }

   class Buffer
   {
   public:
      Buffer() = default;
      Buffer(Buffer const&) = delete;
      Buffer& operator=(Buffer const&) = delete;

      ~Buffer()
      {
         mrti_buffer_free(&_buffer);
      }

      operator mrti_buffer*()
      {
         return &_buffer;
      }

      bool given() const
      {
         return _buffer.data != nullptr;
      }

      std::string text() const
      {
         return given() ? std::string(reinterpret_cast<char const*>(_buffer.data), _buffer.length) : std::string();
      }

      // Of a failure: the name of the exception.
      std::string name() const
      {
         return text().substr(0, text().find('\n'));
      }

      // Of a failure: the details.
      std::string details() const
      {
         size_t const end = text().find('\n');
         return end == std::string::npos ? std::string() : text().substr(end + 1);
      }

   private:
      mrti_buffer _buffer{nullptr, 0, 0};
   };

   // ---- Federate Protocol messages ----

   inline std::string varint(uint64_t value)
   {
      std::string bytes;
      while (value >= 0x80) {
         bytes.push_back(static_cast<char>((value & 0x7f) | 0x80));
         value >>= 7;
      }
      bytes.push_back(static_cast<char>(value));
      return bytes;
   }

   // A field of type string, bytes or message.
   inline std::string field(unsigned number, std::string const& content)
   {
      return varint(number << 3 | 2) + varint(content.size()) + content;
   }

   // A field of type bool, enum or integer.
   inline std::string number(unsigned field, uint64_t value)
   {
      return varint(field << 3) + varint(value);
   }

   struct Field
   {
      unsigned number;
      uint64_t value;      // of a varint
      std::string content; // of a string, bytes or message
   };

   inline std::vector<Field> fields(std::string const& message)
   {
      std::vector<Field> found;
      size_t at = 0;
      auto next = [&]() {
         uint64_t value = 0;
         for (unsigned shift = 0;; shift += 7) {
            uint8_t const byte = static_cast<uint8_t>(message.at(at++));
            value |= static_cast<uint64_t>(byte & 0x7f) << shift;
            if ((byte & 0x80) == 0) {
               return value;
            }
         }
      };
      while (at < message.size()) {
         uint64_t const key = next();
         Field one{static_cast<unsigned>(key >> 3), 0, std::string()};
         one.value = next();
         if ((key & 7) == 2) {
            one.content = message.substr(at, static_cast<size_t>(one.value));
            at += static_cast<size_t>(one.value);
         } else if ((key & 7) != 0) {
            throw std::runtime_error("a wire type these messages do not use");
         }
         found.push_back(one);
      }
      return found;
   }

   // The content of the first field with this number; empty without one.
   inline std::string content(std::string const& message, unsigned number)
   {
      for (Field const& field : fields(message)) {
         if (field.number == number) {
            return field.content;
         }
      }
      return std::string();
   }

   // The value of the first varint with this number; zero without one.
   inline uint64_t value(std::string const& message, unsigned number)
   {
      for (Field const& field : fields(message)) {
         if (field.number == number) {
            return field.value;
         }
      }
      return 0;
   }

   // Which alternative a CallRequest, CallResponse, CallbackRequest or CallbackResponse holds.
   inline unsigned alternative(std::string const& message)
   {
      std::vector<Field> const found = fields(message);
      return found.size() == 1 ? found.front().number : 0;
   }

   // The messages of mrti_mock_take_requests and mrti_mock_callback_responses.
   inline std::vector<std::string> split(std::string const& framed)
   {
      std::vector<std::string> messages;
      for (size_t at = 0; at < framed.size();) {
         size_t length = 0;
         for (int i = 0; i < 4; ++i) {
            length = length << 8 | static_cast<uint8_t>(framed.at(at++));
         }
         messages.push_back(framed.substr(at, length));
         at += length;
      }
      return messages;
   }

   // Alternatives of CallRequest. The one of the CallResponse has the next number.
   constexpr unsigned createFederationExecution = 6;
   constexpr unsigned destroyFederationExecution = 12;
   constexpr unsigned listFederationExecutions = 13;
   constexpr unsigned joinFederationExecution = 15;
   constexpr unsigned publishInteractionClass = 38;
   constexpr unsigned subscribeInteractionClass = 49;
   constexpr unsigned sendInteraction = 64;
   constexpr unsigned getInteractionClassHandle = 135;
   constexpr unsigned exceptionData = 1; // of CallResponse

   // Alternatives of CallbackRequest.
   constexpr unsigned connectionLost = 1;
   constexpr unsigned reportFederationExecutions = 2;
   constexpr unsigned announceSynchronizationPoint = 8;
   constexpr unsigned initiateFederateSave = 10;
   constexpr unsigned federationSaved = 12;
   constexpr unsigned receiveInteraction = 33;

   // Alternatives of CallbackResponse.
   constexpr unsigned callbackSucceeded = 1;
   constexpr unsigned callbackFailed = 2;

   // A FomModule with one interaction class, HLAinteractionRoot.Hail.
   inline std::string fomModule()
   {
      std::string const module =
         "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
         "<objectModel xmlns=\"http://standards.ieee.org/IEEE1516-2025\">\n"
         "  <modelIdentification><name>Native</name><type>FOM</type><version>1.0</version>\n"
         "    <description>Of the tests of the core</description></modelIdentification>\n"
         "  <interactions><interactionClass><name>HLAinteractionRoot</name>\n"
         "    <interactionClass><name>Hail</name><sharing>PublishSubscribe</sharing>\n"
         "      <transportation>HLAreliable</transportation><order>Receive</order>\n"
         "    </interactionClass>\n"
         "  </interactionClass></interactions>\n"
         "</objectModel>\n";
      return field(1, field(1, "Native.xml") + field(2, module));
   }

   // ---- Waiting ----

   // A flag threads wait for.
   class Signal
   {
   public:
      void set()
      {
         std::lock_guard<std::mutex> lock(_mutex);
         _set = true;
         _changed.notify_all();
      }

      bool isSet()
      {
         std::lock_guard<std::mutex> lock(_mutex);
         return _set;
      }

      // False when it was not set in time.
      bool wait(std::chrono::milliseconds limit = patience)
      {
         std::unique_lock<std::mutex> lock(_mutex);
         return _changed.wait_for(lock, limit, [this] { return _set; });
      }

   private:
      std::mutex _mutex;
      std::condition_variable _changed;
      bool _set = false;
   };

   // Waits until the condition holds; false when it does not in time.
   inline bool eventually(std::function<bool()> const& condition)
   {
      auto const deadline = std::chrono::steady_clock::now() + patience;
      while (!condition()) {
         if (std::chrono::steady_clock::now() > deadline) {
            return false;
         }
         std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
      return true;
   }

   // ---- Callbacks ----

   // Receives the callbacks of the connections it is given to, which it must outlive: declare it before the
   // ambassador.
   class Receiver
   {
   public:
      struct Callback
      {
         std::string request;
         std::string timeName;
         bool timeGiven;
         std::thread::id thread;
      };

      // Runs inside each callback; what it returns is the failure, none when empty.
      std::function<std::string(std::string const& request)> during;
      // Runs inside the release function.
      std::function<void()> atRelease;

      std::vector<Callback> callbacks()
      {
         std::lock_guard<std::mutex> lock(_mutex);
         return _callbacks;
      }

      size_t count()
      {
         return callbacks().size();
      }

      int released()
      {
         std::lock_guard<std::mutex> lock(_mutex);
         return _released;
      }

      // The largest number of callbacks in progress at one time.
      int overlap()
      {
         std::lock_guard<std::mutex> lock(_mutex);
         return _overlap;
      }

      bool inProgress()
      {
         std::lock_guard<std::mutex> lock(_mutex);
         return _inProgress != 0;
      }

      // A callback after the release function, or during it.
      bool afterRelease()
      {
         std::lock_guard<std::mutex> lock(_mutex);
         return _afterRelease;
      }

      std::thread::id releasedBy()
      {
         std::lock_guard<std::mutex> lock(_mutex);
         return _releasedBy;
      }

      bool waitFor(size_t callbacks)
      {
         std::unique_lock<std::mutex> lock(_mutex);
         return _changed.wait_for(lock, patience, [&] { return _callbacks.size() >= callbacks; });
      }

      static void deliver(void* context, mrti_bytes const* request, size_t pieces, mrti_bytes timeName,
                          mrti_buffer* failure)
      {
         std::string message;
         for (size_t i = 0; i < pieces; ++i) {
            message += text(request[i]);
         }
         static_cast<Receiver*>(context)->receive(message, timeName, failure);
      }

      static void release(void* context)
      {
         Receiver* const self = static_cast<Receiver*>(context);
         if (self->atRelease) {
            self->atRelease();
         }
         std::lock_guard<std::mutex> lock(self->_mutex);
         ++self->_released;
         self->_afterRelease = self->_afterRelease || self->_inProgress != 0;
         self->_releasedBy = std::this_thread::get_id();
      }

   private:
      void receive(std::string const& message, mrti_bytes timeName, mrti_buffer* failure)
      {
         Callback callback{message, text(timeName), timeName.data != nullptr, std::this_thread::get_id()};
         {
            std::lock_guard<std::mutex> lock(_mutex);
            _callbacks.push_back(callback);
            _overlap = std::max(_overlap, ++_inProgress);
            _afterRelease = _afterRelease || _released != 0;
            _changed.notify_all();
         }
         if (during) {
            std::string const wrong = during(message);
            if (!wrong.empty()) {
               mrti_buffer_set(failure, lend(wrong));
            }
         }
         std::lock_guard<std::mutex> lock(_mutex);
         --_inProgress;
      }

      static std::string text(mrti_bytes bytes)
      {
         return bytes.data == nullptr ? std::string()
                                      : std::string(reinterpret_cast<char const*>(bytes.data), bytes.length);
      }

      std::mutex _mutex;
      std::condition_variable _changed;
      std::vector<Callback> _callbacks;
      std::thread::id _releasedBy;
      int _released = 0;
      int _inProgress = 0;
      int _overlap = 0;
      bool _afterRelease = false;
   };

   // mrti_call with a request that is not cut.
   inline int32_t callInOnePiece(int64_t id, mrti_bytes request, mrti_buffer* response, mrti_buffer* failure)
   {
      return mrti_call(id, &request, 1, response, failure);
   }

   // mrti_connect_receiver with a receiver that gets every callback as a message.
   inline int32_t connectWith(int64_t id, int32_t model, mrti_deliver deliver, mrti_release release, void* context,
                              mrti_bytes configuration, mrti_bytes credentials, mrti_buffer* result,
                              mrti_buffer* failure)
   {
      mrti_receiver const receiver{deliver, nullptr, release, context};
      return mrti_connect_receiver(id, model, &receiver, configuration, credentials, result, failure);
   }

   // ---- Ambassadors ----

   // An RTI ambassador by its number. It keeps the last answer: each thread uses an object of its own.
   class Rti
   {
   public:
      explicit Rti(int64_t id) : id(id)
      {
      }

      // Each of these returns the name of the exception, empty for a success. `details` of the last one.
      std::string connect(int32_t model, Receiver& receiver, std::string const& address = std::string())
      {
         std::string const configuration = field(2, address);
         return outcome([&](mrti_buffer* failure) {
            Buffer result;
            int32_t const status = connectWith(id, model, Receiver::deliver, Receiver::release, &receiver,
                                               address.empty() ? nothing : lend(configuration), nothing, result,
                                               failure);
            answer = result.text();
            return status;
         });
      }

      std::string disconnect()
      {
         return outcome([&](mrti_buffer* failure) { return mrti_disconnect(id, failure); });
      }

      std::string close()
      {
         return outcome([&](mrti_buffer* failure) { return mrti_close(id, failure); });
      }

      std::string join(std::string const& name, std::string const& federation)
      {
         return outcome([&](mrti_buffer* failure) {
            Buffer result;
            int32_t const status =
               mrti_join(id, lend(name), lend("tester"), lend(federation), nothing, result, failure);
            answer = result.text();
            return status;
         });
      }

      std::string resign()
      {
         return outcome([&](mrti_buffer* failure) { return mrti_resign(id, 5, failure); });
      }

      std::string evoke(double minimum)
      {
         return outcome([&](mrti_buffer* failure) { return mrti_evoke_callback(id, minimum, &more, failure); });
      }

      std::string evokeMultiple(double minimum, double maximum)
      {
         return outcome([&](mrti_buffer* failure) {
            return mrti_evoke_multiple_callbacks(id, minimum, maximum, &more, failure);
         });
      }

      // One service: the fields of its request. The fields of the response are in `answer`. An exception of
      // the RTI is returned like a failure.
      std::string call(unsigned service, std::string const& request = std::string())
      {
         std::string const message = field(service, request);
         std::string const failed = outcome([&](mrti_buffer* failure) {
            Buffer response;
            int32_t const status = callInOnePiece(id, lend(message), response, failure);
            answer = response.text();
            return status;
         });
         if (!failed.empty()) {
            return failed;
         }
         unsigned const got = alternative(answer);
         answer = core::content(answer, got);
         if (got == exceptionData) {
            details = core::content(answer, 2);
            return core::content(answer, 1);
         }
         return got == service + 1 ? std::string() : "the response of another service";
      }

      // The state, or -1 when it cannot be told.
      int32_t state()
      {
         int32_t state = -1;
         outcome([&](mrti_buffer* failure) { return mrti_state(id, &state, failure); });
         return state;
      }

      // As if the RTI had sent this callback.
      std::string push(unsigned callback, std::string const& fields = std::string())
      {
         std::string const message = field(callback, fields);
         return outcome([&](mrti_buffer* failure) { return mrti_mock_push_callback(id, lend(message), failure); });
      }

      std::vector<std::string> requests()
      {
         Buffer framed;
         outcome([&](mrti_buffer* failure) { return mrti_mock_take_requests(id, framed, failure); });
         return split(framed.text());
      }

      std::vector<std::string> callbackResponses()
      {
         Buffer framed;
         outcome([&](mrti_buffer* failure) { return mrti_mock_callback_responses(id, framed, failure); });
         return split(framed.text());
      }

      int64_t const id;
      std::string answer;
      std::string details;
      int32_t more = -1;

   private:
      template <typename Function>
      std::string outcome(Function function)
      {
         Buffer failure;
         int32_t const status = function(static_cast<mrti_buffer*>(failure));
         details = failure.details();
         if (status == MRTI_OK) {
            return failure.given() ? "a success with a failure" : "";
         }
         return status == MRTI_FAILED && !failure.name().empty() ? failure.name() : "a failure without a name";
      }
   };

   // An RTI ambassador, freed with this object.
   class Ambassador : public Rti
   {
   public:
      explicit Ambassador(int64_t id) : Rti(id)
      {
      }

      Ambassador(Ambassador const&) = delete;
      Ambassador& operator=(Ambassador const&) = delete;

      ~Ambassador()
      {
         mrti_ambassador_free(id);
      }
   };

   template <typename Function>
   int64_t created(Function function)
   {
      int64_t id = 0;
      Buffer failure;
      if (function(&id, static_cast<mrti_buffer*>(failure)) != MRTI_OK) {
         throw std::runtime_error(failure.text());
      }
      return id;
   }

   inline int64_t newAmbassador()
   {
      return created(mrti_ambassador_new);
   }

   inline int64_t newMock()
   {
      return created(mrti_mock_new);
   }

   // An RTI inside the process, freed with this object.
   class Embedded
   {
   public:
      Embedded() : id(created([](int64_t* id, mrti_buffer* failure) {
         return mrti_embedded_new(nothing, 0.0, id, failure);
      }))
      {
      }

      Embedded(Embedded const&) = delete;
      Embedded& operator=(Embedded const&) = delete;

      ~Embedded()
      {
         mrti_embedded_free(id);
      }

      int64_t ambassador() const
      {
         return created([this](int64_t* ambassador, mrti_buffer* failure) {
            return mrti_ambassador_new_embedded(id, ambassador, failure);
         });
      }

      int64_t const id;
   };
}
