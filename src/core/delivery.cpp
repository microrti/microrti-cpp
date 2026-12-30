// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "core/delivery.h"

#include <exception>

#include <RTI/Exception.h>
#include <RTI/libfedtime/LogicalTimeFactoryFactory.h>

#include "core/callback_failure.h"
#include "core/failure.h"
#include "core/federate_gate.h"
#include "foundation/text.h"

namespace microrti
{
   namespace internal
   {
      using namespace rti1516_2025;

      namespace
      {
         // One connection. The core delivers one callback of a connection at a time.
         struct Delivery
         {
            std::int64_t const ambassador;
            FederateAmbassador& federate;
            std::shared_ptr<FederateGate> const gate;
            CallbackTimes times;

            Delivery(std::int64_t id, FederateAmbassador& receiver)
               : ambassador(id), federate(receiver), gate(FederateGate::of(&receiver))
            {
            }
         };

         // The callbacks the thread is delivering, the innermost first: within a callback of one ambassador the
         // federate may evoke those of another.
         struct InProgress
         {
            Delivery const& delivery;
            InProgress const* const outer;
            static thread_local InProgress const* innermost;

            explicit InProgress(Delivery const& started) : delivery(started), outer(innermost)
            {
               innermost = this;
            }
            ~InProgress()
            {
               innermost = outer;
            }
            InProgress(InProgress const&) = delete;
            InProgress& operator=(InProgress const&) = delete;
         };
         thread_local InProgress const* InProgress::innermost = nullptr;

         // Runs `call` as one callback of the connection.
         template <class Call>
         void deliver(Delivery& delivery, mrti_bytes timeName, Call const& call)
         {
            delivery.times.use(Octets(timeName));
            InProgress const inProgress(delivery);
            GatePass const pass(*delivery.gate);
            call();
         }

         void report(mrti_buffer* failure, std::string const& text) noexcept
         {
            mrti_buffer_set(failure, lend(text));
         }
      }

      void CallbackTimes::use(Octets implementationName)
      {
         std::string name;
         if (implementationName.data != nullptr) {
            name.assign(reinterpret_cast<char const*>(implementationName.data), implementationName.size);
            if (name.empty()) {
               // No RTI should send it (12.13.3.3 b); it can only be the default of 4.5.1 d.
               name = "HLAfloat64Time";
            }
         }
         if (name != _name) {
            _factory.reset();
            _name = name;
         }
      }

      std::unique_ptr<LogicalTime> CallbackTimes::decode(Octets octets)
      {
         if (!_factory && !_name.empty()) {
            _factory = LogicalTimeFactoryFactory::makeLogicalTimeFactory(fromUtf8(_name));
         }
         if (!_factory) {
            throw WireError(_name.empty() ? "a logical time without a joined federation execution"
                                          : "no logical time factory for " + _name);
         }
         try {
            // An empty time is given to the factory in one way, wherever the RTI's message had it.
            void const* const data = octets.size == 0 ? nullptr : octets.data;
            std::unique_ptr<LogicalTime> time = _factory->decodeLogicalTime(data, octets.size);
            if (time) {
               return time;
            }
         } catch (Exception const& error) {
            throw WireError("a logical time that " + _name + " cannot decode: " + toUtf8(error.what()));
         }
         throw WireError("the logical time factory of " + _name + " decoded nothing");
      }

      std::wstring timeNameOfCallback(std::int64_t ambassador)
      {
         for (InProgress const* callback = InProgress::innermost; callback != nullptr; callback = callback->outer) {
            if (callback->delivery.ambassador == ambassador) {
               return fromUtf8(callback->delivery.times.implementationName());
            }
         }
         return std::wstring();
      }

      namespace
      {
         // Whatever the federate throws stops here: the RTI is told, and the next callbacks are delivered (12.12.4).
         // `callback` sets the number of the callback as soon as it knows it.
         template <class Callback>
         void guarded(mrti_buffer* failure, Callback const& callback)
         {
            try {
               int alternative = 0;
               CallbackFailure thrown;
               try {
                  callback(alternative);
                  return;
               } catch (WireError const& error) {
                  // The octets of the RTI, or a time the federate's own library does not decode: no exception of the
                  // federate ambassador, which was not called.
                  thrown.exception = L"RTIinternalError";
                  thrown.text = fromUtf8(error.what());
                  report(failure, error.what());
               } catch (Exception const& error) {
                  thrown.exception = error.name();
                  thrown.text = error.what();
                  // FederateInternalError is the name the RTI is told anyway.
                  bool const known = thrown.exception == L"FederateInternalError";
                  report(failure, toUtf8(known ? thrown.text : thrown.exception + L": " + thrown.text));
               } catch (std::exception const& error) {
                  thrown.exception = L"std::exception";
                  thrown.text = fromUtf8(error.what());
                  report(failure, error.what());
               } catch (...) {
                  report(failure, "the federate ambassador threw something that is no exception class");
               }
               thrown.callback = nameOfCallback(alternative);
               tellCallbackFailure(thrown);
            } catch (...) {
               // Making the text failed as well.
               static std::uint8_t const text[] = "the federate ambassador threw an exception";
               mrti_buffer_set(failure, mrti_bytes{text, sizeof text - 1});
            }
         }
      }

      extern "C" {
         static void microrti_deliver_callback(void* context, mrti_bytes const* request, std::size_t pieces,
                                               mrti_bytes timeName, mrti_buffer* failure)
         {
            guarded(failure, [&](int& alternative) {
               Delivery& delivery = *static_cast<Delivery*>(context);
               Reader reader(request, pieces);
               alternative = reader.next();
               if (alternative == 0) {
                  throw WireError("a callback request without a callback");
               }
               deliver(delivery, timeName,
                       [&] { dispatch(delivery.federate, delivery.times, alternative, reader.message()); });
            });
         }

         static void microrti_receive_callback(void* context, mrti_received const* received, mrti_bytes timeName,
                                               mrti_buffer* failure)
         {
            guarded(failure, [&](int& alternative) {
               Delivery& delivery = *static_cast<Delivery*>(context);
               alternative = received->callback;
               deliver(delivery, timeName, [&] { dispatch(delivery.federate, delivery.times, *received); });
            });
         }

         static void microrti_release_delivery(void* context)
         {
            delete static_cast<Delivery*>(context);
         }
      }

      mrti_receiver newReceiver(std::int64_t ambassador, FederateAmbassador& federate)
      {
         return mrti_receiver{&microrti_deliver_callback, &microrti_receive_callback, &microrti_release_delivery,
                              new Delivery(ambassador, federate)};
      }
   }
}
