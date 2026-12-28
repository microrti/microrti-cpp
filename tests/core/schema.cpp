// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "core/schema.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdexcept>

namespace tests
{
   namespace
   {
      [[noreturn]] void fail(std::string const& what)
      {
         throw std::runtime_error("schema: " + what);
      }

      std::string withoutComments(std::string const& source)
      {
         std::string text;
         for (std::size_t i = 0; i < source.size(); ++i) {
            if (source.compare(i, 2, "//") == 0) {
               i = std::min(source.find('\n', i), source.size() - 1);
            } else if (source.compare(i, 2, "/*") == 0) {
               i = source.find("*/", i) + 1;
               continue;
            }
            text += source[i];
         }
         return text;
      }

      std::vector<std::string> tokensOf(std::string const& text)
      {
         std::vector<std::string> tokens;
         std::string token;
         for (char const c : text) {
            if (std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.') {
               token += c;
               continue;
            }
            if (!token.empty()) {
               tokens.push_back(token);
               token.clear();
            }
            if (c == '{' || c == '}' || c == '=' || c == ';') {
               tokens.push_back(std::string(1, c));
            }
         }
         return tokens;
      }

      std::string varint(unsigned long long value)
      {
         std::string octets;
         while (value >= 0x80) {
            octets += static_cast<char>(static_cast<unsigned char>(value | 0x80));
            value >>= 7;
         }
         return octets + static_cast<char>(value);
      }

      std::string number(double value)
      {
         std::ostringstream stream;
         stream << value;
         return stream.str();
      }

      bool isSet(std::string const& type)
      {
         // Those the C++ API has as a std::set or a std::map: the order of their elements means nothing.
         auto const endsWith = [&](std::string const& end) {
            return type.size() >= end.size() && type.compare(type.size() - end.size(), end.size(), end) == 0;
         };
         return endsWith("HandleSet") || endsWith("HandleValueMap") || type == "ConveyedRegionSet" ||
                type == "ConveyedRegion";
      }

      std::string listed(std::vector<std::string> const& elements)
      {
         std::string text = "[";
         for (std::string const& element : elements) {
            text += (text.size() == 1 ? "" : ", ") + element;
         }
         return text + "]";
      }
   }

   std::string readFile(std::string const& path)
   {
      std::ifstream file(path, std::ios::binary);
      if (!file) {
         fail("cannot read " + path);
      }
      return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
   }

   std::string hex(std::string const& octets)
   {
      std::string text = "#";
      for (unsigned char const c : octets) {
         text += "0123456789abcdef"[c >> 4];
         text += "0123456789abcdef"[c & 0xF];
      }
      return text;
   }

   std::string quoted(std::string const& utf8)
   {
      return '"' + utf8 + '"';
   }

   std::string onTheWire(int field, std::string const& content)
   {
      return varint(static_cast<unsigned long long>(field) << 3 | 2) + varint(content.size()) + content;
   }

   std::string onTheWire(int field, unsigned long long number)
   {
      return varint(static_cast<unsigned long long>(field) << 3) + varint(number);
   }

   std::vector<WireField> splitMessage(std::string const& octets)
   {
      std::vector<WireField> fields;
      std::size_t at = 0;
      auto const next = [&] {
         unsigned long long value = 0;
         for (int shift = 0;; shift += 7) {
            unsigned char const c = static_cast<unsigned char>(octets.at(at++));
            value |= static_cast<unsigned long long>(c & 0x7F) << shift;
            if (c < 0x80) {
               return value;
            }
         }
      };
      while (at < octets.size()) {
         unsigned long long const tag = next();
         WireField field{static_cast<int>(tag >> 3), "", 0, 0};
         switch (tag & 7) {
            case 0:
               field.varint = next();
               break;
            case 1: {
               std::uint64_t bits = 0;
               for (int i = 7; i >= 0; --i) {
                  bits = bits << 8 | static_cast<unsigned char>(octets.at(at + static_cast<std::size_t>(i)));
               }
               std::memcpy(&field.real, &bits, 8);
               at += 8;
               break;
            }
            case 2: {
               std::size_t const length = static_cast<std::size_t>(next());
               if (length > octets.size() - at) {
                  fail("truncated message");
               }
               field.content = octets.substr(at, length);
               at += length;
               break;
            }
            default:
               fail("wire type");
         }
         fields.push_back(field);
      }
      return fields;
   }

   Schema const& Schema::get()
   {
      static Schema const schema;
      return schema;
   }

   Schema::Schema()
   {
      for (char const* const file : {"datatypes", "RTIambassador", "FederateAmbassador"}) {
         std::vector<std::string> const tokens =
            tokensOf(withoutComments(readFile(MICRORTI_SOURCE_DIR "/proto/" + std::string(file) + ".proto")));
         for (std::size_t i = 0; i + 2 < tokens.size(); ++i) {
            if (tokens[i + 2] != "{") {
               continue;
            }
            std::string const name = tokens[i + 1];
            if (tokens[i] == "enum") {
               for (i += 3; tokens.at(i) != "}"; i += 4) {
                  _enums[name][std::stoi(tokens.at(i + 2))] = tokens[i];
               }
            } else if (tokens[i] == "message") {
               Message message{{}, false};
               i += 3;
               if (tokens.at(i) == "oneof") {
                  message.oneof = true;
                  i += 3;
               }
               while (tokens.at(i) != "}") {
                  bool const repeated = tokens[i] == "repeated";
                  i += repeated ? 1 : 0;
                  message.fields.push_back(
                     Field{std::stoi(tokens.at(i + 3)), tokens[i], tokens.at(i + 1), repeated});
                  i += 5;
               }
               i += message.oneof ? 1 : 0;
               _messages[name] = message;
            }
         }
      }
   }

   Message const& Schema::message(std::string const& type) const
   {
      auto const found = _messages.find(type);
      if (found == _messages.end()) {
         fail("no message " + type);
      }
      return found->second;
   }

   bool Schema::isMessage(std::string const& type) const
   {
      return _messages.count(type) != 0;
   }

   bool Schema::isEnum(std::string const& type) const
   {
      return _enums.count(type) != 0;
   }

   std::map<int, std::string> const& Schema::enumerators(std::string const& type) const
   {
      return _enums.at(type);
   }

   Field const& Schema::alternative(std::string const& oneof, std::string const& type) const
   {
      for (Field const& field : message(oneof).fields) {
         if (field.type == type) {
            return field;
         }
      }
      fail(oneof + " has no " + type);
   }

   std::string Schema::showScalar(std::string const& type, std::string const& octets, unsigned long long value,
                                  double real) const
   {
      if (type == "string") {
         return quoted(octets);
      }
      if (type == "bytes") {
         return hex(octets);
      }
      if (type == "bool") {
         return value != 0 ? "true" : "false";
      }
      if (type == "double") {
         return number(real);
      }
      if (type == "uint32" || type == "int32") {
         return std::to_string(value);
      }
      if (isEnum(type)) {
         return enumerators(type).at(static_cast<int>(value));
      }
      return show(type, octets);
   }

   std::string Schema::absent(Field const& field) const
   {
      if (field.repeated) {
         return "[]";
      }
      return _messages.count(field.type) != 0 ? "absent" : showScalar(field.type, "", 0, 0);
   }

   std::map<std::string, std::string> Schema::showFields(std::string const& type, std::string const& octets) const
   {
      Message const& description = message(type);
      std::vector<WireField> const present = splitMessage(octets);
      std::map<std::string, std::string> shown;
      std::size_t known = 0;
      for (Field const& field : description.fields) {
         std::vector<std::string> values;
         for (WireField const& wire : present) {
            if (wire.number == field.number) {
               values.push_back(showScalar(field.type, wire.content, wire.varint, wire.real));
               ++known;
            }
         }
         if (field.repeated && !values.empty()) {
            if (isSet(type)) {
               std::sort(values.begin(), values.end());
            }
            shown[field.name] = listed(values);
         } else if (!values.empty()) {
            shown[field.name] = values.back();
         } else if (!description.oneof) {
            shown[field.name] = absent(field);
         }
      }
      if (known != present.size()) {
         fail("a " + type + " with unknown fields");
      }
      return shown;
   }

   std::string Schema::show(std::string const& type, std::string const& octets) const
   {
      std::map<std::string, std::string> const fields = showFields(type, octets);
      std::string text = "{";
      for (Field const& field : message(type).fields) {
         auto const found = fields.find(field.name);
         if (found != fields.end()) {
            text += (text.size() == 1 ? "" : ", ") + field.name + ": " + found->second;
         }
      }
      return text + "}";
   }

   std::string Schema::sample(std::string const& type, int variant) const
   {
      int count = 0;
      return sample(type, variant, count);
   }

   std::string Schema::sample(std::string const& type, int variant, int& count) const
   {
      if (type == "LogicalTime" || type == "LogicalTimeInterval") {
         // An HLAinteger64Time, greater than the one before.
         ++count;
         std::string const start("\0\0\0\0\0\x01", 6);
         return onTheWire(1, start + static_cast<char>(variant) + static_cast<char>(count));
      }
      std::string octets;
      for (Field const& field : message(type).fields) {
         if (variant % 2 == 1 && field.name.compare(0, 8, "optional") == 0) {
            continue;
         }
         for (int i = 0; i < (field.repeated ? 2 : 1); ++i) {
            ++count;
            std::string const text = field.name + " " + std::to_string(count);
            if (field.type == "string") {
               octets += onTheWire(field.number, text + " \xC3\xA9\xE2\x82\xAC");
            } else if (field.type == "bytes") {
               octets += onTheWire(field.number, text + std::string("\0\xFF", 2));
            } else if (field.type == "bool") {
               octets += onTheWire(field.number, variant % 2 == 0 ? 1ULL : 0ULL);
            } else if (field.type == "uint32") {
               octets += onTheWire(field.number, 1000ULL + static_cast<unsigned long long>(count));
            } else if (field.type == "double") {
               std::string const real(variant % 2 == 0 ? "\0\0\0\0\0\0\x04\x40" : "\0\0\0\0\0\0\xD0\xBF", 8);
               octets += varint(static_cast<unsigned long long>(field.number) << 3 | 1) + real;
            } else if (isEnum(field.type)) {
               std::map<int, std::string> const& names = enumerators(field.type);
               auto const chosen = std::next(names.begin(), (variant + i) % static_cast<int>(names.size()));
               octets += onTheWire(field.number, static_cast<unsigned long long>(chosen->first));
            } else {
               octets += onTheWire(field.number, sample(field.type, variant, count));
            }
         }
      }
      return octets;
   }
}
