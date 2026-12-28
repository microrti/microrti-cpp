// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The messages of the Federate Protocol as the files of proto/ describe them, read when the tests run: what
// tools/gen_cpp.py made of the same files is checked against them. A message has a text form,
// `{name: value, ...}` with every field; `say` (samples.h) gives a value of the API the same form.
#pragma once

#include <map>
#include <string>
#include <vector>

namespace tests
{
   struct Field
   {
      int number;
      std::string type;
      std::string name;
      bool repeated;
   };

   struct Message
   {
      std::vector<Field> fields;
      // The fields are alternatives.
      bool oneof;
   };

   class Schema
   {
   public:
      static Schema const& get();

      Message const& message(std::string const& type) const;
      bool isMessage(std::string const& type) const;
      bool isEnum(std::string const& type) const;
      std::map<int, std::string> const& enumerators(std::string const& type) const;
      // The alternative of a oneof message with this type.
      Field const& alternative(std::string const& oneof, std::string const& type) const;

      // The text form of a message.
      std::string show(std::string const& type, std::string const& octets) const;
      // The text form of each field of a message.
      std::map<std::string, std::string> showFields(std::string const& type, std::string const& octets) const;

      // The octets of a message of this type with every field, or, for an odd `variant`, without those the
      // Federate Protocol calls optional. The values depend on `variant`: enumerations go through all their
      // enumerators, a bool is true for an even one.
      std::string sample(std::string const& type, int variant) const;

   private:
      Schema();
      std::string showScalar(std::string const& type, std::string const& octets, unsigned long long number,
                             double real) const;
      std::string absent(Field const& field) const;
      std::string sample(std::string const& type, int variant, int& count) const;

      std::map<std::string, Message> _messages;
      std::map<std::string, std::map<int, std::string>> _enums;
   };

   // A field with a content, on the wire.
   std::string onTheWire(int field, std::string const& content);
   std::string onTheWire(int field, unsigned long long number);

   std::string readFile(std::string const& path);

   // The octets of a wire message split into fields, without the reader under test.
   struct WireField
   {
      int number;
      std::string content;
      unsigned long long varint;
      double real;
   };
   std::vector<WireField> splitMessage(std::string const& octets);

   std::string quoted(std::string const& utf8);
   std::string hex(std::string const& octets);
}
