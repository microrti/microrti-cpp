// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "core/octets.h"

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>

#include <MicroRTI/Ambassador.h>
#include <RTI/time/HLAfloat64Interval.h>
#include <RTI/time/HLAfloat64Time.h>

#include "core/system.h"

namespace tests
{
   namespace
   {
      // On both sides of the limit from which the library lends a value instead of copying it.
      std::vector<std::size_t> const SIZES{0, 1, 32, 33, 4095, 4096, 4097, std::size_t{1} << 20};

      // Octets that tell their place and the message they belong to.
      std::string pattern(std::size_t size, std::size_t seed)
      {
         std::string octets(size, '\0');
         for (std::size_t i = 0; i < size; ++i) {
            octets[i] = static_cast<char>(static_cast<unsigned char>((i * 31 + i / 251 + seed) & 0xFF));
         }
         return octets;
      }

      // Octets of a federate, lent to the library, `offset` octets after an address where any type may lie. At the
      // end they are no longer what they were.
      class Lent
      {
      public:
         Lent(std::string const& octets, std::size_t offset) : _room(octets.size() + 32, '?'), _size(octets.size())
         {
            std::size_t const past = reinterpret_cast<std::uintptr_t>(&_room[0]) % 16;
            _first = &_room[(16 - past) % 16 + offset];
            octets.copy(_first, _size);
            data.setDataPointer(_first, _size);
         }
         ~Lent()
         {
            for (std::size_t i = 0; i < _size; ++i) {
               _first[i] = '!';
            }
         }
         Lent(Lent const&) = delete;
         Lent& operator=(Lent const&) = delete;

         VariableLengthData data;

      private:
         std::string _room;
         std::size_t _size;
         char* _first;
      };

      // What a message carries: the tag and the two values.
      struct Content
      {
         std::string tag;
         std::vector<std::string> values;
      };

      // One callback: what the federate read within it, and the copies it kept.
      struct Delivered
      {
         Content seen;
         bool aligned;
         VariableLengthData tag;
         std::vector<VariableLengthData> values;
      };

      class Keeper : public NullFederateAmbassador
      {
      public:
         // Runs within every callback with values, once it is kept: with what the library gave, not with the copies.
         std::function<void(VariableLengthData const& first, VariableLengthData const& second,
                            VariableLengthData const& tag)>
            react;

         // Waits until this many callbacks have come since the last time, and takes them.
         std::vector<Delivered> take(RTIambassador& rti, CallbackModel model, std::size_t count)
         {
            auto const complete = [&] { return _kept.size() >= count; };
            std::unique_lock<std::mutex> lock(_mutex);
            if (model == HLA_IMMEDIATE) {
               CHECK(_changed.wait_for(lock, PATIENCE, complete));
            } else {
               lock.unlock();
               CHECK(evokeUntil({&rti}, complete));
               lock.lock();
            }
            std::vector<Delivered> all;
            all.swap(_kept);
            return all;
         }

         void timeRegulationEnabled(LogicalTime const&) override
         {
            keep(AttributeHandleValueMap(), VariableLengthData());
         }
         void reflectAttributeValues(ObjectInstanceHandle const&, AttributeHandleValueMap const& values,
                                     VariableLengthData const& tag, TransportationTypeHandle const&,
                                     FederateHandle const&, RegionHandleSet const*) override
         {
            keep(values, tag);
         }
         void reflectAttributeValues(ObjectInstanceHandle const&, AttributeHandleValueMap const& values,
                                     VariableLengthData const& tag, TransportationTypeHandle const&,
                                     FederateHandle const&, RegionHandleSet const*, LogicalTime const&, OrderType,
                                     OrderType, MessageRetractionHandle const*) override
         {
            keep(values, tag);
         }
         void receiveInteraction(InteractionClassHandle const&, ParameterHandleValueMap const& values,
                                 VariableLengthData const& tag, TransportationTypeHandle const&,
                                 FederateHandle const&, RegionHandleSet const*) override
         {
            keep(values, tag);
         }
         void receiveInteraction(InteractionClassHandle const&, ParameterHandleValueMap const& values,
                                 VariableLengthData const& tag, TransportationTypeHandle const&,
                                 FederateHandle const&, RegionHandleSet const*, LogicalTime const&, OrderType,
                                 OrderType, MessageRetractionHandle const*) override
         {
            keep(values, tag);
         }

      private:
         // No alignment is promised, but federates cast `data()` to a type of theirs (12.12.6.4).
         static bool isAligned(VariableLengthData const& data)
         {
            return reinterpret_cast<std::uintptr_t>(data.data()) % alignof(std::max_align_t) == 0;
         }

         template <class Map>
         void keep(Map const& values, VariableLengthData const& tag)
         {
            Delivered one{Content{text(tag), {}}, isAligned(tag), tag, {}};
            for (auto const& value : values) {
               one.seen.values.push_back(text(value.second));
               one.aligned = one.aligned && isAligned(value.second);
               one.values.push_back(value.second);
            }
            {
               std::lock_guard<std::mutex> const lock(_mutex);
               _kept.push_back(one);
            }
            _changed.notify_all();
            if (react && values.size() == 2) {
               react(values.begin()->second, values.rbegin()->second, tag);
            }
         }

         std::mutex _mutex;
         std::condition_variable _changed;
         std::vector<Delivered> _kept;
      };

      void checkDelivered(std::vector<Delivered> const& delivered, std::vector<Content> const& sent)
      {
         REQUIRE(delivered.size() == sent.size());
         for (std::size_t i = 0; i < sent.size(); ++i) {
            CAPTURE(i);
            CAPTURE(sent[i].tag.size());
            // Not compared by CHECK, which would print megabytes.
            CHECK((delivered[i].seen.tag == sent[i].tag));
            CHECK((delivered[i].seen.values == sent[i].values));
            CHECK(delivered[i].aligned);
            CHECK((text(delivered[i].tag) == sent[i].tag));
            REQUIRE(delivered[i].values.size() == sent[i].values.size());
            for (std::size_t j = 0; j < sent[i].values.size(); ++j) {
               CHECK((text(delivered[i].values[j]) == sent[i].values[j]));
            }
         }
      }

      // Two federates of a federation execution of foms/Fleet.xml.
      class Pair
      {
      public:
         Keeper atSender;
         Keeper atReceiver;

         Pair(Connect const& connect, CallbackModel model, std::wstring const& module = fom("Fleet.xml"))
            : _model(model)
         {
            std::wstring const federation = uniqueName(L"Octets");
            connect(*_sender, atSender, model);
            connect(*_receiver, atReceiver, model);
            _sender->createFederationExecution(federation, module);
            _sender->joinFederationExecution(L"sender", L"test", federation);
            _receiver->joinFederationExecution(L"receiver", L"test", federation);
            ObjectClassHandle const vehicle = _sender->getObjectClassHandle(L"Vehicle");
            _name = _sender->getAttributeHandle(vehicle, L"Name");
            _position = _sender->getAttributeHandle(vehicle, L"Position");
            _hail = _sender->getInteractionClassHandle(L"Hail");
            _from = _sender->getParameterHandle(_hail, L"Sender");
            _said = _sender->getParameterHandle(_hail, L"Text");
            for (RTIambassador* const rti : {_sender.get(), _receiver.get()}) {
               rti->publishInteractionClass(_hail);
               rti->subscribeInteractionClass(_hail);
            }
            _sender->publishObjectClassAttributes(vehicle, AttributeHandleSet{_name, _position});
            _receiver->subscribeObjectClassAttributes(vehicle, AttributeHandleSet{_name, _position});
            _car = _sender->registerObjectInstance(vehicle);
            // Attributes of different orders would come in two callbacks.
            _sender->changeAttributeOrderType(_car, AttributeHandleSet{_name, _position}, RECEIVE);
            _sender->enableTimeRegulation(HLAfloat64Interval(1));
            atSender.take(*_sender, model, 1);
         }

         // Sends the content by each of the four services, and changes it as soon as the service has returned.
         void send(Content const& content, std::size_t offset)
         {
            auto const lent = [&](std::function<void(VariableLengthData const&, VariableLengthData const&,
                                                     VariableLengthData const&)> const& service) {
               Lent const first(content.values[0], offset);
               Lent const second(content.values[1], offset);
               Lent const tag(content.tag, offset);
               service(first.data, second.data, tag.data);
               sent.push_back(content);
            };
            HLAfloat64Time const time(5);
            typedef VariableLengthData const& Data;
            lent([&](Data first, Data second, Data tag) {
               _sender->updateAttributeValues(_car, attributes(first, second), tag);
            });
            lent([&](Data first, Data second, Data tag) {
               _sender->updateAttributeValues(_car, attributes(first, second), tag, time);
            });
            lent([&](Data first, Data second, Data tag) {
               _sender->sendInteraction(_hail, parameters(first, second), tag);
            });
            lent([&](Data first, Data second, Data tag) {
               _sender->sendInteraction(_hail, parameters(first, second), tag, time);
            });
         }

         // An update and an interaction with `count` values each, of a module that `fleetWith` made.
         void sendMany(std::size_t count)
         {
            ObjectClassHandle const vehicle = _sender->getObjectClassHandle(L"Vehicle");
            AttributeHandleSet handles;
            AttributeHandleValueMap ofObject;
            ParameterHandleValueMap ofInteraction;
            for (std::size_t i = 0; i < count; ++i) {
               VariableLengthData const value = data(pattern(i % 50, i));
               AttributeHandle const attribute = _sender->getAttributeHandle(vehicle, L"A" + std::to_wstring(i));
               handles.insert(attribute);
               ofObject[attribute] = value;
               ofInteraction[_sender->getParameterHandle(_hail, L"P" + std::to_wstring(i))] = value;
            }
            _sender->publishObjectClassAttributes(vehicle, handles);
            _receiver->subscribeObjectClassAttributes(vehicle, handles);
            _sender->updateAttributeValues(_sender->registerObjectInstance(vehicle), ofObject, data("object"));
            sent.push_back(Content{"object", textsOf(ofObject)});
            _sender->sendInteraction(_hail, ofInteraction, data("interaction"));
            sent.push_back(Content{"interaction", textsOf(ofInteraction)});
         }

         // The receiver sends an interaction back, with the octets of somebody else.
         void sendBack(VariableLengthData const& first, VariableLengthData const& second,
                       VariableLengthData const& tag)
         {
            _receiver->sendInteraction(_hail, parameters(first, second), tag);
         }

         // What was sent since the last time, and what came of it.
         std::vector<Content> sent;
         std::vector<Delivered> received()
         {
            return atReceiver.take(*_receiver, _model, sent.size());
         }
         std::vector<Delivered> receivedBack(std::size_t count)
         {
            return atSender.take(*_sender, _model, count);
         }

      private:
         template <class Map>
         static std::vector<std::string> textsOf(Map const& values)
         {
            std::vector<std::string> texts;
            for (auto const& value : values) {
               texts.push_back(text(value.second));
            }
            return texts;
         }

         // The maps lend the octets as well: a copy of a VariableLengthData would have its own.
         template <class Map, class Handle>
         static Map lending(Handle const& one, VariableLengthData const& first, Handle const& other,
                            VariableLengthData const& second)
         {
            Map values;
            values[one].setDataPointer(const_cast<void*>(first.data()), first.size());
            values[other].setDataPointer(const_cast<void*>(second.data()), second.size());
            return values;
         }
         AttributeHandleValueMap attributes(VariableLengthData const& first, VariableLengthData const& second) const
         {
            return lending<AttributeHandleValueMap>(_name, first, _position, second);
         }
         ParameterHandleValueMap parameters(VariableLengthData const& first, VariableLengthData const& second) const
         {
            return lending<ParameterHandleValueMap>(_from, first, _said, second);
         }

         CallbackModel const _model;
         std::unique_ptr<RTIambassador> const _sender = makeAmbassador();
         std::unique_ptr<RTIambassador> const _receiver = makeAmbassador();
         AttributeHandle _name;
         AttributeHandle _position;
         InteractionClassHandle _hail;
         ParameterHandle _from;
         ParameterHandle _said;
         ObjectInstanceHandle _car;
      };

      // foms/Fleet.xml with `count` attributes A0, A1... more in Vehicle, and as many parameters P0, P1... in Hail.
      std::string fleetWith(std::size_t count)
      {
         std::string module = contentOf(std::string(MICRORTI_TEST_FOMS) + "/Fleet.xml");
         auto const insert = [&](char const* element, char const* first, char const* letter, char const* others) {
            std::string all;
            for (std::size_t i = 0; i < count; ++i) {
               all += std::string("<") + element + "><name>" + letter + std::to_string(i) +
                      "</name><dataType>HLAunicodeString</dataType>" + others + "</" + element + ">\n";
            }
            std::size_t const name = module.find(std::string("<name>") + first + "</name>");
            REQUIRE(name != std::string::npos);
            module.insert(module.rfind(std::string("<") + element + ">", name), all);
         };
         insert("attribute", "Name", "A",
                "<ownership>DivestAcquire</ownership><sharing>PublishSubscribe</sharing>"
                "<transportation>HLAreliable</transportation><order>Receive</order>");
         insert("parameter", "Sender", "P", "");
         return module;
      }

      Content content(std::size_t size, std::size_t otherSize, std::size_t seed)
      {
         return Content{pattern(size, seed), {pattern(size, seed + 1), pattern(otherSize, seed + 2)}};
      }
   }

   void exchangeOctets(Connect const& connect, CallbackModel model)
   {
      CAPTURE(model);
      std::vector<Content> sent;
      std::vector<Delivered> delivered;
      {
         Pair pair(connect, model);
         for (std::size_t i = 0; i < SIZES.size(); ++i) {
            for (std::size_t const offset : {std::size_t{0}, std::size_t{1}}) {
               pair.send(content(SIZES[i], SIZES[(i + 3) % SIZES.size()], 10 * i + offset), offset);
            }
         }
         delivered = pair.received();
         sent = pair.sent;
      }
      // The copies outlive the callback, the message and the federation.
      checkDelivered(delivered, sent);
   }

   void throwWithOctets(Connect const& connect, CallbackModel model)
   {
      CAPTURE(model);
      std::mutex mutex;
      std::size_t told = 0;
      microrti::setCallbackFailureHandler([&](microrti::CallbackFailure const& failure) {
         std::lock_guard<std::mutex> const lock(mutex);
         told += failure.exception == L"FederateInternalError" && failure.text == L"on purpose" ? 1 : 0;
      });
      {
         Pair pair(connect, model);
         std::size_t callbacks = 0;
         // Every other callback fails.
         pair.atReceiver.react = [&](VariableLengthData const&, VariableLengthData const&,
                                     VariableLengthData const&) {
            if (++callbacks % 2 == 1) {
               throw FederateInternalError(L"on purpose");
            }
         };
         for (std::size_t const size : {std::size_t{100}, std::size_t{5000}, std::size_t{200000}}) {
            pair.send(content(size, 4096, size), 0);
            pair.send(content(size, 4096, size + 1), 1);
         }
         checkDelivered(pair.received(), pair.sent);
      }
      microrti::setCallbackFailureHandler(microrti::CallbackFailureHandler());
      CHECK(told == 12);
   }

   void sendOctetsBack(Connect const& connect, CallbackModel model)
   {
      CAPTURE(model);
      Pair pair(connect, model);
      pair.atReceiver.react = [&](VariableLengthData const& first, VariableLengthData const& second,
                                  VariableLengthData const& tag) { pair.sendBack(first, second, tag); };
      for (std::size_t i = 0; i < SIZES.size(); ++i) {
         pair.send(content(SIZES[i], SIZES[SIZES.size() - 1 - i], i), 1);
      }
      std::size_t const count = pair.sent.size();
      checkDelivered(pair.received(), pair.sent);
      checkDelivered(pair.receivedBack(count), pair.sent);
   }

   void exchangeManyValues(Connect const& connect, CallbackModel model)
   {
      CAPTURE(model);
      Directory directory;
      Pair pair(connect, model, wide(directory.write("Many.xml", fleetWith(1000))));
      pair.sendMany(1000);
      checkDelivered(pair.received(), pair.sent);
   }
}
