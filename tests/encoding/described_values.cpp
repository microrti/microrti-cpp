// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "described_values.h"

#include <algorithm>
#include <iterator>
#include <type_traits>
#include <utility>

#include <RTI/encoding/HLAextendableVariantRecord.h>
#include <RTI/encoding/HLAvariantRecord.h>

namespace encoding_tests
{
   namespace
   {
      unsigned int const DEPTH = 4;

      typedef DescribedValues::Type Type;
      typedef DescribedValues::Value Value;

      unsigned int boundaryOf(DescribedValues::Kind kind)
      {
         switch (kind) {
         case DescribedValues::OCTET: return 1;
         case DescribedValues::INTEGER16: return 2;
         case DescribedValues::INTEGER32:
         case DescribedValues::TEXT:
         case DescribedValues::VARIABLE: return 4;
         case DescribedValues::INTEGER64:
         case DescribedValues::EXTENDABLE: return 8;
         default: return 1;
         }
      }

      // ---- The encoder of its own

      void pad(Octets& out, unsigned int boundary)
      {
         while (out.size() % boundary != 0) {
            out.push_back(0);
         }
      }

      void put(Octets& out, std::uint64_t number, unsigned int size)
      {
         for (unsigned int left = size; left > 0; --left) {
            out.push_back(static_cast<Octet>(static_cast<unsigned char>(number >> (8 * (left - 1)))));
         }
      }

      void put(Octets& out, Type const& type, Value const& value)
      {
         pad(out, type.boundary());
         switch (type.kind) {
         case DescribedValues::TEXT:
            put(out, value.text.size(), 4);
            for (wchar_t unit : value.text) {
               put(out, static_cast<std::uint64_t>(unit), 2);
            }
            break;
         case DescribedValues::RECORD:
            for (std::size_t i = 0; i < type.parts.size(); ++i) {
               put(out, type.parts[i], value.parts[i]);
            }
            break;
         case DescribedValues::VARIANT:
         case DescribedValues::EXTENDABLE: {
            std::shared_ptr<Type const> const alternative = type.alternatives.at(static_cast<int>(value.number));
            put(out, value.number, boundaryOf(type.discriminant));
            if (type.kind == DescribedValues::EXTENDABLE) {
               Octets const content = alternative ? DescribedValues::octets(*alternative, value.parts[0]) : Octets();
               pad(out, 4);
               put(out, content.size(), 4);
               pad(out, 8);
               out.insert(out.end(), content.begin(), content.end());
            } else if (alternative) {
               pad(out, type.alternativeBoundary());
               put(out, *alternative, value.parts[0]);
            }
            break;
         }
         case DescribedValues::VARIABLE:
         case DescribedValues::FIXED:
            if (type.kind == DescribedValues::VARIABLE) {
               put(out, value.parts.size(), 4);
            }
            for (Value const& element : value.parts) {
               put(out, type.parts[0], element);
            }
            break;
         default: put(out, value.number, type.boundary()); break;
         }
      }
   }

   unsigned int DescribedValues::Type::alternativeBoundary() const
   {
      unsigned int boundary = 1;
      for (auto const& alternative : alternatives) {
         boundary = std::max(boundary, alternative.second ? alternative.second->boundary() : 1);
      }
      return boundary;
   }

   unsigned int DescribedValues::Type::boundary() const
   {
      unsigned int boundary = boundaryOf(kind);
      for (Type const& part : parts) {
         boundary = std::max(boundary, part.boundary());
      }
      return kind == VARIANT ? std::max(boundaryOf(discriminant), alternativeBoundary()) : boundary;
   }

   std::string DescribedValues::Type::text() const
   {
      std::string text(1, "osiltRVEAF"[kind]);
      if (kind == FIXED) {
         text += std::to_string(size);
      }
      if (kind == VARIANT || kind == EXTENDABLE) {
         text += "osil"[discriminant];
      }
      if (kind >= RECORD) {
         text += '(';
         for (Type const& part : parts) {
            text += part.text();
         }
         for (auto const& alternative : alternatives) {
            text += std::to_string(alternative.first) + (alternative.second ? alternative.second->text() : "-");
         }
         text += ')';
      }
      return text;
   }

   Octets DescribedValues::octets(Type const& type, Value const& value)
   {
      Octets out;
      put(out, type, value);
      return out;
   }

   // ---- Datatypes and values

   DescribedValues::DescribedValues(unsigned int seed)
      : _random(seed),
        _leavesOut(false),
        _byAddress(false),
        _undescribed(false),
        _partial(false),
        _kept(),
        _later()
   {
   }

   unsigned int DescribedValues::below(unsigned int limit)
   {
      return static_cast<unsigned int>(_random() % limit);
   }

   DescribedValues::Type DescribedValues::type()
   {
      return typeOf(DEPTH);
   }

   DescribedValues::Type DescribedValues::typeOf(unsigned int depth)
   {
      Type type;
      type.kind = static_cast<Kind>(below(TEXT + 1));
      if (depth == DEPTH) {
         type.kind = RECORD;
      } else if (depth > 0 && below(3) > 0) {
         type.kind = static_cast<Kind>(RECORD + below(KINDS - RECORD));
      }
      switch (type.kind) {
      case RECORD:
         for (unsigned int fields = 1 + below(3); fields > 0; --fields) {
            type.parts.push_back(typeOf(depth - 1));
         }
         break;
      case VARIANT:
      case EXTENDABLE:
         type.discriminant = below(2) == 0 ? OCTET : INTEGER32;
         for (unsigned int key = 1 + below(3); key > 0; --key) {
            // One has data: the API cannot tell a datatype of which no enumerator has any from one nobody described.
            bool const none = key > 1 && below(4) == 0;
            type.alternatives[static_cast<int>(key)] =
               none ? nullptr : std::make_shared<Type const>(typeOf(depth - 1));
         }
         break;
      case FIXED: type.size = below(4); type.parts.push_back(typeOf(depth - 1)); break;
      case VARIABLE: type.parts.push_back(typeOf(depth - 1)); break;
      default: break;
      }
      return type;
   }

   DescribedValues::Value DescribedValues::value(Type const& type)
   {
      Value value;
      switch (type.kind) {
      case TEXT: value.text = std::wstring(L"abc").substr(below(4)); break;
      case RECORD:
         for (Type const& part : type.parts) {
            value.parts.push_back(this->value(part));
         }
         break;
      case VARIANT:
      case EXTENDABLE: {
         unsigned int const known = static_cast<unsigned int>(type.alternatives.size());
         auto const chosen = std::next(type.alternatives.begin(), below(known));
         value.number = static_cast<std::uint64_t>(chosen->first);
         if (chosen->second) {
            value.parts.push_back(this->value(*chosen->second));
         }
         break;
      }
      case VARIABLE:
      case FIXED:
         for (unsigned int left = type.kind == FIXED ? type.size : below(4); left > 0; --left) {
            value.parts.push_back(this->value(type.parts[0]));
         }
         break;
      default: value.number = (static_cast<std::uint64_t>(_random()) << 32) | _random(); break;
      }
      return value;
   }

   // ---- The elements of the library

   void DescribedValues::leaveOut()
   {
      _leavesOut = true;
   }

   DataElement* DescribedValues::kept(Element element)
   {
      _kept.push_back(std::move(element));
      return _kept.back().get();
   }

   Element DescribedValues::element(Type const& type, Value const& value)
   {
      _undescribed = false;
      _partial = false;
      _byAddress = below(3) == 0;
      // The library may have refused the last element before it was whole.
      _later.clear();
      Element element = made(type, value, ALL);
      for (std::function<void()> const& action : _later) {
         action();
      }
      return element;
   }

   Element DescribedValues::blank(Type const& type)
   {
      return element(type, value(type));
   }

   Element DescribedValues::made(Type const& type, Value const& value, Says says)
   {
      switch (type.kind) {
      case OCTET: return octet(static_cast<int>(value.number & 0xFF)).clone();
      case INTEGER16: return int16(static_cast<int>(value.number & 0xFFFF)).clone();
      case INTEGER32: return int32(static_cast<Integer32>(value.number)).clone();
      case INTEGER64: return int64(static_cast<Integer64>(value.number)).clone();
      case TEXT: return HLAunicodeString(value.text).clone();
      case RECORD: return fieldsOf(type, value, says);
      case VARIANT:
         return type.discriminant == OCTET
            ? variantsOf<HLAvariantRecordT<HLAoctet>, HLAoctet>(type, value, says)
            : variantsOf<HLAvariantRecordT<HLAinteger32BE>, HLAinteger32BE>(type, value, says);
      case EXTENDABLE:
         return type.discriminant == OCTET
            ? variantsOf<HLAextendableVariantRecordT<HLAoctet>, HLAoctet>(type, value, says)
            : variantsOf<HLAextendableVariantRecordT<HLAinteger32BE>, HLAinteger32BE>(type, value, says);
      default: return elementsOf(type, value, says);
      }
   }

   Element DescribedValues::fieldsOf(Type const& type, Value const& value, Says says)
   {
      std::unique_ptr<HLAfixedRecord> record(new HLAfixedRecord());
      for (std::size_t i = 0; i < type.parts.size(); ++i) {
         // A field that was described, and is replaced by an element that is not.
         bool const replaced = says == ALL && _leavesOut && below(3) == 0;
         if (replaced) {
            record->appendElement(*prototype(type.parts[i], ALL));
            _partial = true;
         }
         Element field = made(type.parts[i], value.parts[i], replaced ? WHAT_IT_HOLDS : says);
         if (!_byAddress) {
            replaced ? record->set(i, *field) : record->appendElement(*field);
         } else {
            replaced ? record->setElementPointer(i, kept(std::move(field)))
                     : record->appendElementPointer(kept(std::move(field)));
         }
      }
      return Element(std::move(record));
   }

   template <class Record, class Discriminant>
   Element DescribedValues::variantsOf(Type const& type, Value const& value, Says says)
   {
      typedef typename std::decay<decltype(Discriminant().get())>::type Number;
      std::unique_ptr<Record> made(new Record());
      Record* const record = made.get();
      if (says == NOTHING) {
         return Element(std::move(made));
      }
      std::vector<std::function<void()>> actions;
      _partial = _partial || (says != ALL && _byAddress);
      for (auto const& alternative : type.alternatives) {
         Discriminant const key(static_cast<Number>(alternative.first));
         bool const held = alternative.first == static_cast<int>(value.number);
         bool const given = says == ALL || held;
         if (alternative.second && given) {
            Value const of = held ? value.parts[0] : this->value(*alternative.second);
            Element variant = this->made(*alternative.second, of, says);
            if (_byAddress) {
               DataElement* const pointer = kept(std::move(variant));
               actions.push_back([=] { record->addVariantPointer(key, pointer); });
            } else {
               record->addVariant(key, *variant);
            }
         } else if (given || below(4) == 0) {
            // An enumerator without alternative; or one that has some, and was selected before without it.
            actions.push_back([=] { record->setDiscriminant(key); });
         }
      }
      Discriminant const selected(static_cast<Number>(value.number));
      actions.push_back([=] { record->setDiscriminant(selected); });
      if (_byAddress && below(2) == 0) {
         _later.insert(_later.end(), actions.begin(), actions.end());
      } else {
         for (std::function<void()> const& action : actions) {
            action();
         }
      }
      return Element(std::move(made));
   }

   // One that has what it says when it is copied, and whose arrays leave nothing out.
   Element DescribedValues::prototype(Type const& type, Says says)
   {
      bool const leavesOut = _leavesOut;
      bool const byAddress = _byAddress;
      _leavesOut = false;
      _byAddress = false;
      Element element = made(type, value(type), says);
      _leavesOut = leavesOut;
      _byAddress = byAddress;
      return element;
   }

   Element DescribedValues::elementsOf(Type const& type, Value const& value, Says says)
   {
      Type const& part = type.parts[0];
      std::size_t const size = value.parts.size();
      _partial = _partial || (says != ALL && _byAddress);
      // Who says all: the prototype, or one of the elements drawn at random. If none does, somebody else must.
      Says ofPrototype = ALL;
      std::size_t all = size;
      if (says == NOTHING) {
         ofPrototype = NOTHING;
      } else if (says == WHAT_IT_HOLDS) {
         ofPrototype = below(2) == 0 ? NOTHING : WHAT_IT_HOLDS;
      } else if (_leavesOut && below(3) > 0) {
         // Alone with some of the variants, a prototype is taken at its word: nothing tells that there are others.
         ofPrototype = size == 0 || below(2) == 0 ? NOTHING : WHAT_IT_HOLDS;
         _undescribed = _undescribed || size == 0;
         all = size == 0 ? 0 : below(static_cast<unsigned int>(size));
      }

      bool const leavesOut = _leavesOut;
      std::vector<Element> elements;
      for (std::size_t i = 0; i < size; ++i) {
         // What the one that says all left out inside, the others would only say in part, and nobody could see it.
         _leavesOut = leavesOut && size == 1 && says == ALL && ofPrototype != WHAT_IT_HOLDS;
         bool const saysAll = i == all || (says == ALL && !leavesOut);
         Says const each = saysAll ? ALL : says == NOTHING ? NOTHING : WHAT_IT_HOLDS;
         elements.push_back(made(part, value.parts[i], each));
      }
      _leavesOut = leavesOut;

      Element const first = prototype(part, ofPrototype);
      if (type.kind == FIXED) {
         std::unique_ptr<HLAfixedArray> array(new HLAfixedArray(*first, size));
         for (std::size_t i = 0; i < size && says != NOTHING; ++i) {
            _byAddress ? array->setElementPointer(i, kept(std::move(elements[i]))) : array->set(i, *elements[i]);
         }
         return Element(std::move(array));
      }
      std::unique_ptr<HLAvariableArray> array(new HLAvariableArray(*first));
      for (std::size_t i = 0; i < size && says != NOTHING; ++i) {
         _byAddress ? array->addElementPointer(kept(std::move(elements[i]))) : array->addElement(*elements[i]);
      }
      return Element(std::move(array));
   }
}
