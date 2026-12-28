// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The predefined authorization service (12.6): the credentials HLAplainTextPassword, the authorizer
// HLAauthorizer and its factory. The answers are those of the RTI of MicroRTI, which has an HLAauthorizer of
// its own and does not ask this one: this one serves an authorization library that forwards the standard name
// here (12.12.1.1).

#include <cstdint>
#include <cstdlib>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#if defined(_WIN32)
   #if !defined(NOMINMAX)
      #define NOMINMAX
   #endif
   #if !defined(WIN32_LEAN_AND_MEAN)
      #define WIN32_LEAN_AND_MEAN
   #endif
   #include <windows.h>
#endif

#include <RTI/Exception.h>
#include <RTI/auth/Authorizer.h>
#include <RTI/auth/AuthorizerFactory.h>
#include <RTI/auth/HLAauthorizerFactoryFactory.h>
#include <RTI/auth/HLAnoCredentials.h>
#include <RTI/auth/HLAplainTextPassword.h>

#include "foundation/text.h"

namespace rti1516_2025
{
   namespace
   {
      std::size_t const COUNT_LENGTH = 4;

      bool isHighSurrogate(std::uint32_t unit)
      {
         return unit >= 0xD800 && unit <= 0xDBFF;
      }

      bool isLowSurrogate(std::uint32_t unit)
      {
         return unit >= 0xDC00 && unit <= 0xDFFF;
      }

      void append(std::vector<unsigned char>& octets, std::uint32_t unit)
      {
         octets.push_back(static_cast<unsigned char>(unit >> 8));
         octets.push_back(static_cast<unsigned char>(unit & 0xFF));
      }

      // An HLAunicodeString: the number of UTF-16 units on four octets, then the units, all big endian. Half a
      // surrogate pair goes as it is, for the RTI to refuse (InvalidCredentials): it is never replaced, which
      // would make one password out of several.
      VariableLengthData encodeText(std::wstring const& text)
      {
         std::vector<unsigned char> octets(COUNT_LENGTH);
         octets.reserve(COUNT_LENGTH + 2 * text.size());
         for (wchar_t const character : text) {
            std::uint32_t const c = sizeof(wchar_t) == 2 ? static_cast<std::uint16_t>(character)
                                                         : static_cast<std::uint32_t>(character);
            if (c > 0x10FFFF) {
               throw CouldNotEncode(L"the password holds a number that is no Unicode character");
            }
            if (c > 0xFFFF) {
               append(octets, 0xD800 + ((c - 0x10000) >> 10));
               append(octets, 0xDC00 + ((c - 0x10000) & 0x3FF));
            } else {
               append(octets, c);
            }
         }
         std::size_t const units = (octets.size() - COUNT_LENGTH) / 2;
         if (units > static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max())) {
            throw CouldNotEncode(L"the password is too long");
         }
         for (std::size_t i = 0; i < COUNT_LENGTH; ++i) {
            octets[i] = static_cast<unsigned char>(units >> (8 * (COUNT_LENGTH - 1 - i)));
         }
         return VariableLengthData(octets.data(), octets.size());
      }

      // False when the octets are not exactly one HLAunicodeString of valid UTF-16.
      bool decodeText(VariableLengthData const& data, std::wstring& text)
      {
         unsigned char const* const octets = static_cast<unsigned char const*>(data.data());
         if (data.size() < COUNT_LENGTH) {
            return false;
         }
         std::uint32_t count = 0;
         for (std::size_t i = 0; i < COUNT_LENGTH; ++i) {
            count = (count << 8) | octets[i];
         }
         std::size_t const length = data.size() - COUNT_LENGTH;
         if (length % 2 != 0 || length / 2 != count
             || count > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max())) {
            return false;
         }
         auto const unitAt = [octets](std::size_t i) {
            unsigned char const* const unit = octets + COUNT_LENGTH + 2 * i;
            return (static_cast<std::uint32_t>(unit[0]) << 8) | unit[1];
         };
         text.clear();
         for (std::size_t i = 0; i < count; ++i) {
            std::uint32_t const unit = unitAt(i);
            if (isLowSurrogate(unit)) {
               return false;
            }
            if (!isHighSurrogate(unit)) {
               text.push_back(static_cast<wchar_t>(unit));
               continue;
            }
            ++i;
            if (i == count || !isLowSurrogate(unitAt(i))) {
               return false;
            }
            std::uint32_t const low = unitAt(i);
#if WCHAR_MAX > 0xFFFF
            text.push_back(static_cast<wchar_t>(0x10000 + ((unit - 0xD800) << 10) + (low - 0xDC00)));
#else
            text.push_back(static_cast<wchar_t>(unit));
            text.push_back(static_cast<wchar_t>(low));
#endif
         }
         return true;
      }

      // The global password of 12.6. The standard leaves its place to the RID; that of the RTI of MicroRTI is
      // the file the RTI reads, and this library, which has no RID, takes the password from the environment.
      // Empty when there is none, or when it is not UTF-8.
      std::wstring configuredPassword()
      {
#if defined(_WIN32)
         wchar_t const* const variable = L"MICRORTI_AUTHORIZER_PASSWORD";
         std::vector<wchar_t> buffer(256);
         for (;;) {
            DWORD const size = static_cast<DWORD>(buffer.size());
            DWORD const length = GetEnvironmentVariableW(variable, buffer.data(), size);
            if (length < size) {
               return std::wstring(buffer.data(), length);
            }
            buffer.resize(length);
         }
#else
         char const* const value = std::getenv("MICRORTI_AUTHORIZER_PASSWORD");
         if (value == nullptr) {
            return std::wstring();
         }
         std::string const password(value);
         std::wstring const text = microrti::internal::fromUtf8(password);
         return microrti::internal::toUtf8(text) == password ? text : std::wstring();
#endif
      }

      // Compares two passwords without stopping at the first difference.
      bool same(std::wstring const& a, std::wstring const& b)
      {
         if (a.size() != b.size()) {
            return false;
         }
         std::uint32_t difference = 0;
         for (std::size_t i = 0; i < a.size(); ++i) {
            difference |= static_cast<std::uint32_t>(a[i]) ^ static_cast<std::uint32_t>(b[i]);
         }
         return difference == 0;
      }

      // One password for every operation. Without a password nothing is authorized.
      class PasswordAuthorizer : public Authorizer
      {
      public:
         explicit PasswordAuthorizer(std::wstring const& password) : _password(password) {}

         AuthorizationResult authorizeRtiOperation(Credentials const& credentials) override
         {
            return check(credentials);
         }

         AuthorizationResult authorizeFederationOperation(
            Credentials const& credentials, std::wstring const&) override
         {
            return check(credentials);
         }

         AuthorizationResult authorizeFederateOperation(Credentials const& credentials, std::wstring const&,
            std::wstring const&, std::wstring const&) override
         {
            return check(credentials);
         }

         std::wstring getName() const override
         {
            return L"HLAauthorizer";
         }

      private:
         AuthorizationResult check(Credentials const& credentials) const
         {
            if (credentials.getType() == L"HLAnoCredentials") {
               return credentials.getData().size() == 0
                         ? AuthorizationResult(AuthorizationResult::UNAUTHORIZED, L"credentials are required")
                         : AuthorizationResult(AuthorizationResult::INVALID_CREDENTIALS,
                              L"HLAnoCredentials shall have empty data");
            }
            if (credentials.getType() != L"HLAplainTextPassword") {
               return AuthorizationResult(AuthorizationResult::UNAUTHORIZED,
                  L"unrecognized credentials type '" + credentials.getType() + L"'");
            }
            std::wstring given;
            if (!decodeText(credentials.getData(), given)) {
               return AuthorizationResult(AuthorizationResult::INVALID_CREDENTIALS,
                  L"the data of HLAplainTextPassword credentials is not an HLAunicodeString");
            }
            if (_password.empty()) {
               return AuthorizationResult(
                  AuthorizationResult::UNAUTHORIZED, L"no password is configured for the HLAauthorizer");
            }
            return same(given, _password)
                      ? AuthorizationResult(AuthorizationResult::AUTHORIZED)
                      : AuthorizationResult(AuthorizationResult::UNAUTHORIZED, L"wrong password");
         }

         std::wstring _password;
      };

      class PasswordAuthorizerFactory : public AuthorizerFactory
      {
      public:
         // The authorizer keeps the password there is now.
         std::unique_ptr<Authorizer> getAuthorizer() override
         {
            return std::unique_ptr<Authorizer>(new PasswordAuthorizer(configuredPassword()));
         }

         std::wstring getName() const override
         {
            return L"HLAauthorizer";
         }
      };
   }

   std::unique_ptr<AuthorizerFactory> HLAauthorizerFactoryFactory::getAuthorizerFactory(
      std::wstring const& authorizerName)
   {
      std::unique_ptr<AuthorizerFactory> factory;
      if (authorizerName == L"HLAauthorizer") {
         factory.reset(new PasswordAuthorizerFactory());
      }
      return factory;
   }

   // The type as a literal: see HLAlogicalTimeFactoryFactory.
   HLAplainTextPassword::HLAplainTextPassword(std::wstring const& password)
      : Credentials(L"HLAplainTextPassword", encodeText(password))
   {
   }

   // Any octets: the RTI says whether they are valid credentials.
   HLAplainTextPassword::HLAplainTextPassword(VariableLengthData const& encodedPassword)
      : Credentials(L"HLAplainTextPassword", encodedPassword)
   {
   }

   HLAplainTextPassword::~HLAplainTextPassword() noexcept = default;

   HLAplainTextPassword::HLAplainTextPassword(HLAplainTextPassword const& rhs) = default;

   HLAplainTextPassword& HLAplainTextPassword::operator=(HLAplainTextPassword const& rhs) = default;

   std::wstring HLAplainTextPassword::decode()
   {
      std::wstring password;
      if (!decodeText(getData(), password)) {
         throw CouldNotDecode(L"the data of HLAplainTextPassword credentials is not an HLAunicodeString");
      }
      return password;
   }

   // Declared by the standard header, and of no use to the constructor: no member function may be called
   // before the base class is made.
   VariableLengthData HLAplainTextPassword::encode(std::wstring const& basicString)
   {
      return encodeText(basicString);
   }
}
