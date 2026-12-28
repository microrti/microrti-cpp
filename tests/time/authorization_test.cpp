// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The predefined authorization service (12.5, 12.6): HLAplainTextPassword and HLAauthorizer.

#include <cstdint>
#include <cstdlib>
#include <memory>

#include <RTI/auth/Authorizer.h>
#include <RTI/auth/AuthorizerFactory.h>
#include <RTI/auth/HLAauthorizerFactoryFactory.h>
#include <RTI/auth/HLAnoCredentials.h>
#include <RTI/auth/HLAplainTextPassword.h>

#include "time/support.h"

using namespace rti1516_2025;
using support::data;
using support::hex;

namespace
{
   // The password of the authorizer, in the environment as UTF-8. Restores what was there.
   class PasswordVariable
   {
   public:
      explicit PasswordVariable(char const* value)
      {
#if defined(_WIN32)
         _putenv_s(NAME, value == nullptr ? "" : value);
#else
         char const* const before = std::getenv(NAME);
         _wasSet = before != nullptr;
         _before = _wasSet ? before : "";
         if (value == nullptr) {
            unsetenv(NAME);
         } else {
            setenv(NAME, value, 1);
         }
#endif
      }

      PasswordVariable(PasswordVariable const&) = delete;
      PasswordVariable& operator=(PasswordVariable const&) = delete;

      ~PasswordVariable()
      {
#if defined(_WIN32)
         _putenv_s(NAME, "");
#else
         if (_wasSet) {
            setenv(NAME, _before.c_str(), 1);
         } else {
            unsetenv(NAME);
         }
#endif
      }

   private:
      static constexpr char const* NAME = "MICRORTI_AUTHORIZER_PASSWORD";
#if !defined(_WIN32)
      bool _wasSet = false;
      std::string _before;
#endif
   };

   std::unique_ptr<Authorizer> authorizer()
   {
      return HLAauthorizerFactoryFactory::getAuthorizerFactory(L"HLAauthorizer")->getAuthorizer();
   }

   // The answer to the three questions, which has to be one.
   AuthorizationResult::Code codeOf(Authorizer& service, Credentials const& credentials)
   {
      AuthorizationResult::Code const code = service.authorizeRtiOperation(credentials).getCode();
      CHECK(service.authorizeFederationOperation(credentials, L"Restaurant").getCode() == code);
      CHECK(service.authorizeFederateOperation(credentials, L"Restaurant", L"", L"Waiter").getCode() == code);
      return code;
   }
}

TEST_CASE("a password is encoded as an HLAunicodeString")
{
   HLAplainTextPassword password(L"Ab");
   CHECK(password.getType() == HLAplainTextPasswordType);
   CHECK(hex(password.getData()) == "0000000200410062");
   CHECK(password.decode() == L"Ab");

   CHECK(hex(HLAplainTextPassword(L"").getData()) == "00000000");
   CHECK(HLAplainTextPassword(L"").decode().empty());
   // One unit, then a surrogate pair.
   CHECK(hex(HLAplainTextPassword(L"\u00E9").getData()) == "0000000100e9");
   CHECK(hex(HLAplainTextPassword(L"\U0001F600").getData()) == "00000002d83dde00");
   CHECK(HLAplainTextPassword(L"a\u5BC6\U0001F600b\U0010FFFF").decode() == L"a\u5BC6\U0001F600b\U0010FFFF");
   CHECK(HLAplainTextPassword(std::wstring(L"a\0b", 3)).decode() == std::wstring(L"a\0b", 3));
   // The count takes more than one octet.
   std::wstring const longer(300, L'x');
   HLAplainTextPassword longPassword(longer);
   CHECK(longPassword.getData().size() == 604);
   CHECK(hex(longPassword.getData()).substr(0, 12) == "0000012c0078");
   CHECK(longPassword.decode() == longer);
}

TEST_CASE("half a surrogate pair is encoded as it is and no longer decodes")
{
   HLAplainTextPassword half(std::wstring(1, static_cast<wchar_t>(0xD83D)));
   CHECK(hex(half.getData()) == "00000001d83d");
   CHECK_THROWS_AS(half.decode(), CouldNotDecode);
}

#if WCHAR_MAX > 0xFFFF
TEST_CASE("a number that is no Unicode character is CouldNotEncode")
{
   std::wstring const text(1, static_cast<wchar_t>(0x110000));
   CHECK_THROWS_AS(HLAplainTextPassword{text}, CouldNotEncode);
}
#endif

TEST_CASE("encoded password data are kept as they are and decoded on request")
{
   HLAplainTextPassword good(data("0000000200410062"));
   CHECK(good.getType() == L"HLAplainTextPassword");
   CHECK(good.decode() == L"Ab");

   for (char const* const wrong : {"", "000000", "00000001", "0000000100", "00000001004100", "0000000100410062",
           "000000020041", "ffffffff", "80000000", "00000001d83d", "00000001de00", "00000002d83d0041",
           "00000002de00d83d"}) {
      CAPTURE(wrong);
      HLAplainTextPassword password(data(wrong));
      CHECK(hex(password.getData()) == hex(data(wrong)));
      CHECK_THROWS_AS(password.decode(), CouldNotDecode);
   }
}

TEST_CASE("password credentials are copied and assigned")
{
   HLAplainTextPassword first(L"first");
   HLAplainTextPassword copy(first);
   HLAplainTextPassword other(L"other");
   CHECK(&(first = other) == &first);
   CHECK(first.decode() == L"other");
   CHECK(copy.decode() == L"first");
   CHECK(copy.getType() == L"HLAplainTextPassword");
}

TEST_CASE("only the standard name has an authorizer")
{
   std::unique_ptr<AuthorizerFactory> const factory =
      HLAauthorizerFactoryFactory::getAuthorizerFactory(HLAauthorizerName);
   REQUIRE(factory);
   CHECK(factory->getName() == L"HLAauthorizer");
   std::unique_ptr<Authorizer> const service = factory->getAuthorizer();
   REQUIRE(service);
   CHECK(service->getName() == L"HLAauthorizer");

   CHECK_FALSE(HLAauthorizerFactoryFactory::getAuthorizerFactory(L""));
   CHECK_FALSE(HLAauthorizerFactoryFactory::getAuthorizerFactory(L"hlaauthorizer"));
   CHECK_FALSE(HLAauthorizerFactoryFactory::getAuthorizerFactory(L"HLAauthorizer2"));
}

TEST_CASE("the matching password alone is authorized")
{
   PasswordVariable const variable("open \xC3\xA9sam\xF0\x9F\x98\x80");
   std::unique_ptr<Authorizer> const service = authorizer();
#if !defined(_WIN32)
   CHECK(codeOf(*service, HLAplainTextPassword(L"open \u00E9sam\U0001F600")) == AuthorizationResult::AUTHORIZED);
#endif
   for (wchar_t const* const wrong :
      {L"", L"open", L"open \u00E9sam", L"open \u00E9sam\U0001F601", L"Open \u00E9sam\U0001F600"}) {
      CHECK(codeOf(*service, HLAplainTextPassword(wrong)) == AuthorizationResult::UNAUTHORIZED);
   }
   CHECK(service->authorizeRtiOperation(HLAplainTextPassword(L"open")).getMessage() == L"wrong password");
}

TEST_CASE("credentials that are not a password")
{
   PasswordVariable const variable("sesame");
   std::unique_ptr<Authorizer> const service = authorizer();
   CHECK(codeOf(*service, HLAplainTextPassword(L"sesame")) == AuthorizationResult::AUTHORIZED);
   // The password and a null character after it.
   HLAplainTextPassword const longer(std::wstring(L"sesame\0", 7));
   CHECK(codeOf(*service, longer) == AuthorizationResult::UNAUTHORIZED);
   CHECK(codeOf(*service, HLAplainTextPassword(data("00000001"))) == AuthorizationResult::INVALID_CREDENTIALS);
   CHECK(codeOf(*service, HLAnoCredentials()) == AuthorizationResult::UNAUTHORIZED);
   Credentials const notEmpty(L"HLAnoCredentials", data("00"));
   CHECK(codeOf(*service, notEmpty) == AuthorizationResult::INVALID_CREDENTIALS);

   Credentials const unknown(L"Certificate", HLAplainTextPassword(L"sesame").getData());
   CHECK(codeOf(*service, unknown) == AuthorizationResult::UNAUTHORIZED);
   CHECK(service->authorizeRtiOperation(unknown).getMessage().find(L"Certificate") != std::wstring::npos);
}

TEST_CASE("without a password nothing is authorized")
{
   for (char const* const value : {static_cast<char const*>(nullptr), ""}) {
      PasswordVariable const variable(value);
      std::unique_ptr<Authorizer> const service = authorizer();
      CHECK(codeOf(*service, HLAplainTextPassword(L"")) == AuthorizationResult::UNAUTHORIZED);
      CHECK(codeOf(*service, HLAplainTextPassword(L"sesame")) == AuthorizationResult::UNAUTHORIZED);
      CHECK(codeOf(*service, HLAnoCredentials()) == AuthorizationResult::UNAUTHORIZED);
   }
#if !defined(_WIN32)
   // Not UTF-8: no password, and not the one its replacement would be.
   PasswordVariable const variable("\xFF");
   CHECK(codeOf(*authorizer(), HLAplainTextPassword(L"\uFFFD")) == AuthorizationResult::UNAUTHORIZED);
#endif
}

TEST_CASE("an authorizer keeps the password there was when it was made")
{
   std::unique_ptr<Authorizer> service;
   {
      PasswordVariable const variable("before");
      service = authorizer();
   }
   PasswordVariable const variable("after");
   CHECK(codeOf(*service, HLAplainTextPassword(L"before")) == AuthorizationResult::AUTHORIZED);
   CHECK(codeOf(*service, HLAplainTextPassword(L"after")) == AuthorizationResult::UNAUTHORIZED);
   CHECK(codeOf(*authorizer(), HLAplainTextPassword(L"after")) == AuthorizationResult::AUTHORIZED);
}
