// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// Datatypes and values drawn at random: their octets by an encoder of its own, written from IEEE 1516.2-2025,
// 4.14.10, which knows the whole datatype, and the elements of the library that hold them, which may describe less.
#pragma once

#include <functional>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "checks.h"

namespace encoding_tests
{
   class DescribedValues
   {
   public:
      enum Kind
      {
         OCTET,
         INTEGER16,
         INTEGER32,
         INTEGER64,
         TEXT,
         RECORD,
         VARIANT,
         EXTENDABLE,
         VARIABLE,
         FIXED,
         KINDS
      };

      // The fields of a record, or the element of an array; the alternatives of a variant record, null for none.
      struct Type
      {
         unsigned int boundary() const;
         unsigned int alternativeBoundary() const;
         std::string text() const;

         Kind kind = OCTET;
         std::vector<Type> parts;
         std::map<int, std::shared_ptr<Type const>> alternatives;
         // Of the discriminant.
         Kind discriminant = OCTET;
         unsigned int size = 0;
      };

      struct Value
      {
         // A number, or the discriminant of a variant record.
         std::uint64_t number = 0;
         std::wstring text;
         std::vector<Value> parts;
      };

      explicit DescribedValues(unsigned int seed);

      // The outermost is a record, so that something is placed behind something else.
      Type type();
      Value value(Type const& type);
      static Octets octets(Type const& type, Value const& value);

      // From now on one description is enough: the others are left out, or all are.
      void leaveOut();

      // An element that holds the value.
      Element element(Type const& type, Value const& value);

      // An element that holds another, to decode into.
      Element blank(Type const& type);

      // True if the last element may miss a description that nothing replaces.
      bool undescribed() const { return _undescribed; }

      // True if a part of the last element may not have every variant and is not in an array that adds them: it is of
      // the caller, or was put in the place of a field. It does not take any value.
      bool partial() const { return _partial; }

   private:
      // What an element says of its datatype.
      enum Says
      {
         ALL,
         WHAT_IT_HOLDS,
         NOTHING
      };

      unsigned int below(unsigned int limit);
      Type typeOf(unsigned int depth);
      Element made(Type const& type, Value const& value, Says says);
      Element fieldsOf(Type const& type, Value const& value, Says says);
      template <class Record, class Discriminant> Element variantsOf(Type const& type, Value const& value, Says says);
      Element elementsOf(Type const& type, Value const& value, Says says);
      Element prototype(Type const& type, Says says);
      DataElement* kept(Element element);

      std::mt19937 _random;
      bool _leavesOut;
      // The parts are of the caller, whose variant records may get their variants when all is made.
      bool _byAddress;
      bool _undescribed;
      bool _partial;
      std::vector<Element> _kept;
      std::vector<std::function<void()>> _later;
   };
}
