// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The header and native/src/ffi.rs say the same; versions and buffers.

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
   std::string file(std::string const& path)
   {
      std::ifstream stream(std::string(MICRORTI_NATIVE_DIR) + path, std::ios::binary);
      REQUIRE_MESSAGE(stream.good(), "cannot read native/" << path);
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

   Functions ofTheHeader()
   {
      std::string const text = withoutComments(file("/include/microrti_core.h"));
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

   Functions ofTheCore()
   {
      std::map<std::string, std::string> const inC{
         {"i32", "int32_t"},
         {"i64", "int64_t"},
         {"u32", "uint32_t"},
         {"f64", "double"},
         {"Input", "mrti_bytes"},
         {"*const Input", "mrti_bytes const*"},
         {"usize", "size_t"},
         {"*mut Buffer", "mrti_buffer*"},
         {"*mut i32", "int32_t*"},
         {"*mut i64", "int64_t*"},
         {"*mut f64", "double*"},
         {"*mut c_void", "void*"},
         {"Option<AtExit>", "mrti_at_exit"},
         {"Option<Deliver>", "mrti_deliver"},
         {"Option<Release>", "mrti_release"}};
      std::string const text = file("/src/ffi.rs");
      std::regex const definition("#\\[unsafe\\(no_mangle\\)\\][^{]*?extern \"C\" fn (\\w+)"
                                  "\\(([^)]*)\\)( -> (\\w+))? \\{");
      Functions functions;
      for (std::sregex_iterator it(text.begin(), text.end(), definition), end; it != end; ++it) {
         std::vector<std::string> types;
         for (std::string const& one : parameters((*it)[2])) {
            std::string const type = one.substr(one.find(": ") + 2);
            types.push_back(inC.count(type) != 0 ? inC.at(type) : "unknown type " + type);
         }
         functions[(*it)[1]] = signature(types, (*it)[4].matched ? inC.at((*it)[4]) : "void");
      }
      return functions;
   }
}

TEST_CASE("the header declares the functions the core defines, with the same types")
{
   Functions const header = ofTheHeader();
   Functions const defined = ofTheCore();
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
