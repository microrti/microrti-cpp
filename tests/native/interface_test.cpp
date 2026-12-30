// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The header and native/src/ffi.rs say the same, and what the last release said; versions and buffers.

#include <doctest.h>

#include <fstream>
#include <map>
#include <regex>
#include <sstream>

#include "core.h"

using core::Buffer;
using core::lend;
using core::nothing;

namespace
{
   std::string const HEADER = MICRORTI_NATIVE_DIR "/include/microrti_core.h";
   std::string const CORE = MICRORTI_NATIVE_DIR "/src/ffi.rs";
   std::string const RELEASED = MICRORTI_RELEASED_DIR "/microrti_core.h";

   std::string file(std::string const& path)
   {
      std::ifstream stream(path, std::ios::binary);
      REQUIRE_MESSAGE(stream.good(), "cannot read " << path);
      std::ostringstream text;
      text << stream.rdbuf();
      return text.str();
   }

   std::string squeeze(std::string const& text)
   {
      std::string const single = std::regex_replace(text, std::regex("\\s+"), " ");
      return std::regex_replace(single, std::regex("^ | $"), "");
   }

   // By hand: a regular expression needs too deep a recursion for long comments with some libraries.
   std::string withoutComments(std::string text)
   {
      for (size_t start = 0; (start = text.find("/*", start)) != std::string::npos;) {
         size_t const end = text.find("*/", start);
         text.erase(start, end == std::string::npos ? end : end + 2 - start);
      }
      return text;
   }

   std::vector<std::string> parameters(std::string const& list)
   {
      std::vector<std::string> found;
      std::istringstream stream(list);
      for (std::string one; std::getline(stream, one, ',');) {
         if (!squeeze(one).empty()) {
            found.push_back(squeeze(one));
         }
      }
      return found;
   }

   // Name of a function to `(types of the parameters) -> type of the result`, both as C types.
   using Functions = std::map<std::string, std::string>;

   std::string signature(std::vector<std::string> const& types, std::string const& result)
   {
      std::string text = "(";
      for (std::string const& type : types) {
         text += (text.size() > 1 ? ", " : "") + type;
      }
      return text + ") -> " + result;
   }

   // What a type of native/src/ffi.rs is in the header.
   std::string inC(std::string const& type)
   {
      static std::map<std::string, std::string> const types{
         {"i32", "int32_t"},
         {"i64", "int64_t"},
         {"u32", "uint32_t"},
         {"f64", "double"},
         {"Input", "mrti_bytes"},
         {"*const Input", "mrti_bytes const*"},
         {"usize", "size_t"},
         {"*const u8", "const uint8_t*"},
         {"*mut u8", "uint8_t*"},
         {"*mut Buffer", "mrti_buffer*"},
         {"*mut i32", "int32_t*"},
         {"*mut i64", "int64_t*"},
         {"*mut f64", "double*"},
         {"*mut c_void", "void*"},
         {"*const Pair", "mrti_pair const*"},
         {"Carried", "mrti_message"},
         {"*const Carried", "mrti_message const*"},
         {"*const Callback", "mrti_received const*"},
         {"*const Receiver", "mrti_receiver const*"},
         {"Option<AtExit>", "mrti_at_exit"},
         {"Option<Deliver>", "mrti_deliver"},
         {"Option<Receive>", "mrti_receive"},
         {"Option<Release>", "mrti_release"}};
      return types.count(type) != 0 ? types.at(type) : "unknown type " + type;
   }

   Functions functionsOf(std::string const& header)
   {
      std::string const text = withoutComments(file(header));
      std::regex const declaration("(\\w+) (mrti_\\w+)\\(([^)]*)\\);");
      std::regex const parameter("(.*\\W)\\w+");
      Functions functions;
      for (std::sregex_iterator it(text.begin(), text.end(), declaration), end; it != end; ++it) {
         std::vector<std::string> types;
         for (std::string const& one : parameters((*it)[3])) {
            std::smatch parts;
            if (one != "void" && std::regex_match(one, parts, parameter)) {
               types.push_back(squeeze(parts[1]));
            }
         }
         functions[(*it)[2]] = signature(types, (*it)[1]);
      }
      return functions;
   }

   Functions functionsOfTheCore()
   {
      std::string const text = file(CORE);
      std::regex const definition("#\\[unsafe\\(no_mangle\\)\\][^{]*?extern \"C\" fn (\\w+)"
                                  "\\(([^)]*)\\)( -> (\\w+))? \\{");
      Functions functions;
      for (std::sregex_iterator it(text.begin(), text.end(), definition), end; it != end; ++it) {
         std::vector<std::string> types;
         for (std::string const& one : parameters((*it)[2])) {
            types.push_back(inC(one.substr(one.find(": ") + 2)));
         }
         functions[(*it)[1]] = signature(types, (*it)[4].matched ? inC((*it)[4]) : "void");
      }
      return functions;
   }

   // Name of a structure or of a type of function to its members or parameters, in order, as C types.
   using Layouts = std::map<std::string, std::string>;

   Layouts layoutsOf(std::string const& header)
   {
      std::string const text = withoutComments(file(header));
      Layouts layouts;
      std::regex const structure("typedef struct (\\w+) \\{([^}]*)\\} \\w+;");
      for (std::sregex_iterator it(text.begin(), text.end(), structure), end; it != end; ++it) {
         std::istringstream members((*it)[2]);
         for (std::string one; std::getline(members, one, ';');) {
            std::smatch parts;
            std::string const member = squeeze(one);
            if (std::regex_match(member, parts, std::regex("(.*\\W)(\\w+)"))) {
               layouts[(*it)[1]] += parts[2].str() + ": " + squeeze(parts[1]) + "; ";
            }
         }
      }
      std::regex const function("typedef void \\(\\*(\\w+)\\)\\(([^)]*)\\);");
      for (std::sregex_iterator it(text.begin(), text.end(), function), end; it != end; ++it) {
         for (std::string const& one : parameters((*it)[2])) {
            std::smatch parts;
            if (std::regex_match(one, parts, std::regex("(.*\\W)(\\w+)"))) {
               layouts[(*it)[1]] += parts[2].str() + ": " + squeeze(parts[1]) + "; ";
            }
         }
      }
      return layouts;
   }

   Layouts layoutsOfTheCore()
   {
      std::string const text = file(CORE);
      std::map<std::string, std::string> const names{
         {"Input", "mrti_bytes"},       {"Buffer", "mrti_buffer"},     {"Pair", "mrti_pair"},
         {"Carried", "mrti_message"},   {"Callback", "mrti_received"}, {"Receiver", "mrti_receiver"},
         {"Deliver", "mrti_deliver"},   {"Receive", "mrti_receive"},   {"Release", "mrti_release"}};
      auto const name = [&](std::string const& type) {
         return names.count(type) != 0 ? names.at(type) : "unknown type " + type;
      };
      Layouts layouts;
      std::regex const definition("(#\\[repr\\(C\\)\\]\\s+(#\\[derive[^\\n]*\\s+)?pub struct (\\w+) \\{([^}]*)\\})"
                                  "|(pub type (\\w+) = unsafe extern \"C\" fn\\(([^)]*)\\);)");
      for (std::sregex_iterator it(text.begin(), text.end(), definition), end; it != end; ++it) {
         bool const structure = (*it)[1].matched;
         std::string& layout = layouts[name(structure ? (*it)[3] : (*it)[6])];
         for (std::string const& one : parameters(structure ? (*it)[4] : (*it)[7])) {
            layout += one.substr(0, one.find(": ")) + ": " + inC(one.substr(one.find(": ") + 2)) + "; ";
         }
      }
      return layouts;
   }

   // Name of a constant to its value.
   std::map<std::string, std::string> constantsOf(std::string const& header)
   {
      std::string const text = withoutComments(file(header));
      std::regex const constant("#define (MRTI_\\w+)[ \t]+([^\r\n]*)");
      std::map<std::string, std::string> constants;
      for (std::sregex_iterator it(text.begin(), text.end(), constant), end; it != end; ++it) {
         constants[(*it)[1]] = squeeze((*it)[2]);
      }
      return constants;
   }

   // What of `before` is not in `now`, or not the same there; empty when everything is.
   std::string changes(std::map<std::string, std::string> const& before, std::map<std::string, std::string> const& now)
   {
      std::string text;
      for (auto const& one : before) {
         auto const same = now.find(one.first);
         if (same == now.end()) {
            text += one.first + " is gone\n";
         } else if (same->second != one.second) {
            text += one.first + ": " + one.second + "\n   is now " + same->second + "\n";
         }
      }
      return text;
   }
}

TEST_CASE("the structures and the types of functions of the header are those of the core")
{
   Layouts const header = layoutsOf(HEADER);
   Layouts const defined = layoutsOfTheCore();
   CHECK(header.size() == 9);
   for (auto const& layout : header) {
      CAPTURE(layout.first);
      REQUIRE(defined.count(layout.first) == 1);
      CHECK(layout.second == defined.at(layout.first));
   }
   CHECK(defined.size() == header.size());
}

TEST_CASE("the header declares the functions the core defines, with the same types")
{
   Functions const header = functionsOf(HEADER);
   Functions const defined = functionsOfTheCore();
   CHECK(header.size() > 30);
   for (auto const& function : header) {
      CAPTURE(function.first);
      REQUIRE(defined.count(function.first) == 1);
      CHECK(function.second == defined.at(function.first));
   }
   for (auto const& function : defined) {
      CAPTURE(function.first);
      CHECK(header.count(function.first) == 1);
   }
}

// The libraries of that release may meet this core. A signature or a structure that has to change takes a new name.
TEST_CASE("what the last release declared is still there, unchanged")
{
   Functions const functions = functionsOf(RELEASED);
   CHECK(functions.size() > 40);
   CHECK(changes(functions, functionsOf(HEADER)) == "");
   Layouts const layouts = layoutsOf(RELEASED);
   CHECK(layouts.size() >= 4);
   CHECK(changes(layouts, layoutsOf(HEADER)) == "");
   std::map<std::string, std::string> constants = constantsOf(RELEASED);
   CHECK(constants.size() > 5);
   CHECK(constants.erase("MRTI_ABI_VERSION") == 1);
   CHECK(changes(constants, constantsOf(HEADER)) == "");
}

TEST_CASE("the core linked to the tests is the one of the header")
{
   CHECK(mrti_abi_version() == MRTI_ABI_VERSION);
}

TEST_CASE("the versions")
{
   Buffer version;
   Buffer failure;
   CHECK(mrti_core_version(version, failure) == MRTI_OK);
   CHECK(std::regex_match(version.text(), std::regex("[0-9]+\\.[0-9]+\\.[0-9]+.*")));
   CHECK(mrti_hla_version(version, failure) == MRTI_OK);
   CHECK(version.text() == "IEEE 1516-2025");
   CHECK_FALSE(failure.given());
   // Without a place for the answer, nothing is written anywhere.
   CHECK(mrti_core_version(nullptr, nullptr) == MRTI_OK);
   CHECK(mrti_hla_version(nullptr, nullptr) == MRTI_OK);
}

TEST_CASE("a buffer is set, replaced and released")
{
   mrti_buffer buffer{nullptr, 0, 0};
   mrti_buffer_free(&buffer);
   CHECK(buffer.data == nullptr);
   std::string const first(1000, 'a');
   mrti_buffer_set(&buffer, lend(first));
   REQUIRE(buffer.length == 1000);
   CHECK(std::string(reinterpret_cast<char*>(buffer.data), buffer.length) == first);
   // A part of its own content.
   mrti_buffer_set(&buffer, mrti_bytes{buffer.data + 1, 3});
   REQUIRE(buffer.length == 3);
   CHECK(std::string(reinterpret_cast<char*>(buffer.data), buffer.length) == "aaa");
   // Empty is not the same as released.
   mrti_buffer_set(&buffer, lend(std::string()));
   CHECK(buffer.data != nullptr);
   CHECK(buffer.length == 0);
   mrti_buffer_set(&buffer, nothing);
   CHECK(buffer.data != nullptr);
   CHECK(buffer.length == 0);
   mrti_buffer_free(&buffer);
   CHECK(buffer.data == nullptr);
   CHECK(buffer.capacity == 0);
   mrti_buffer_free(&buffer);
   mrti_buffer_free(nullptr);
   mrti_buffer_set(nullptr, lend(first));
}

TEST_CASE("a failure replaces the content of a buffer already filled")
{
   Buffer failure;
   mrti_buffer_set(failure, lend("something else"));
   CHECK(mrti_disconnect(-1, failure) == MRTI_FAILED);
   CHECK(failure.name() == "RTIinternalError");
   CHECK(mrti_disconnect(-1, failure) == MRTI_FAILED);
   CHECK(failure.name() == "RTIinternalError");
   // The caller may not want to know.
   CHECK(mrti_disconnect(-1, nullptr) == MRTI_FAILED);
}

extern "C" int microrti_c_program(char const** problem);

TEST_CASE("the header serves a program written in C")
{
   char const* problem = nullptr;
   CHECK(microrti_c_program(&problem) == 0);
   CHECK(problem == nullptr);
}
