// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include <MicroRTI/Ambassador.h>
#include <MicroRTI/EmbeddedRti.h>

#include <stdexcept>

#include <microrti_core.h>

#include "core/ambassador.h"
#include "core/failure.h"
#include "foundation/text.h"

namespace microrti
{
   using namespace internal;

   // ---- FomUrlPolicy ----

   FomUrlPolicy::FomUrlPolicy(Kind kind, std::wstring const& path) : _kind(kind), _directory(path) {}

   FomUrlPolicy FomUrlPolicy::unrestricted()
   {
      return FomUrlPolicy(UNRESTRICTED, L"");
   }

   FomUrlPolicy FomUrlPolicy::refused()
   {
      return FomUrlPolicy(REFUSED, L"");
   }

   FomUrlPolicy FomUrlPolicy::directory(std::wstring const& path)
   {
      return FomUrlPolicy(DIRECTORY, path);
   }

   FomUrlPolicy::Kind FomUrlPolicy::kind() const
   {
      return _kind;
   }

   std::wstring const& FomUrlPolicy::directoryPath() const
   {
      return _directory;
   }

   // ---- EmbeddedRti ----

   EmbeddedRti::Settings& EmbeddedRti::Settings::withPassword(std::wstring const& password)
   {
      _hasPassword = true;
      _password = password;
      return *this;
   }

   EmbeddedRti::Settings& EmbeddedRti::Settings::withTickPeriod(std::chrono::duration<double> period)
   {
      // Written so that a period that is no number is refused as well.
      if (!(period.count() > 0)) {
         throw std::invalid_argument("the tick period must be positive");
      }
      _tickPeriod = period.count();
      return *this;
   }

   EmbeddedRti::EmbeddedRti() : EmbeddedRti(Settings()) {}

   EmbeddedRti::EmbeddedRti(Settings const& settings) : _rti(0)
   {
      checkVersion();
      CoreBuffer failure;
      std::string const password = toUtf8(settings._password);
      check(mrti_embedded_new(settings._hasPassword ? lend(password) : notGiven(), settings._tickPeriod, &_rti,
                              failure.out()),
            failure);
   }

   EmbeddedRti::EmbeddedRti(std::int64_t rti) : _rti(rti) {}

   EmbeddedRti EmbeddedRti::shared()
   {
      checkVersion();
      CoreBuffer failure;
      std::int64_t rti = 0;
      check(mrti_embedded_shared(&rti, failure.out()), failure);
      // The core does not release this one: any number of objects may stand for it.
      return EmbeddedRti(rti);
   }

   EmbeddedRti::~EmbeddedRti()
   {
      mrti_embedded_free(_rti);
   }

   // The core gives no RTI the number 0, and ignores its release.
   EmbeddedRti::EmbeddedRti(EmbeddedRti&& other) noexcept : _rti(other._rti)
   {
      other._rti = 0;
   }

   EmbeddedRti& EmbeddedRti::operator=(EmbeddedRti&& other) noexcept
   {
      if (this != &other) {
         mrti_embedded_free(_rti);
         _rti = other._rti;
         other._rti = 0;
      }
      return *this;
   }

   std::unique_ptr<rti1516_2025::RTIambassador> EmbeddedRti::createRTIambassador() const
   {
      CoreBuffer failure;
      std::int64_t ambassador = 0;
      check(mrti_ambassador_new_embedded(_rti, &ambassador, failure.out()), failure);
      return std::unique_ptr<rti1516_2025::RTIambassador>(new Ambassador(ambassador));
   }

   namespace
   {
      bool isScheme(std::wstring const& text)
      {
         for (std::size_t i = 0; i < text.size(); ++i) {
            wchar_t const c = text[i];
            bool const letter = (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z');
            bool const other = (c >= L'0' && c <= L'9') || c == L'+' || c == L'-' || c == L'.';
            if (!letter && (i == 0 || !other)) {
               return false;
            }
         }
         return !text.empty();
      }
   }

   void EmbeddedRti::registerScheme(std::wstring const& scheme)
   {
      if (!isScheme(scheme)) {
         throw std::invalid_argument("not an address scheme: " + toUtf8(scheme));
      }
      CoreBuffer failure;
      check(mrti_embedded_register(_rti, lend(toUtf8(scheme)), failure.out()), failure);
   }

   bool EmbeddedRti::unregisterScheme(std::wstring const& scheme)
   {
      CoreBuffer failure;
      std::int32_t removed = 0;
      check(mrti_embedded_unregister(_rti, lend(toUtf8(scheme)), &removed, failure.out()), failure);
      return removed != 0;
   }

   void EmbeddedRti::setFomUrlPolicy(FomUrlPolicy const& policy)
   {
      std::int32_t const kind = policy.kind() == FomUrlPolicy::DIRECTORY ? MRTI_FOM_URLS_DIRECTORY
                                : policy.kind() == FomUrlPolicy::REFUSED ? MRTI_FOM_URLS_REFUSED
                                                                         : MRTI_FOM_URLS_UNRESTRICTED;
      CoreBuffer failure;
      check(mrti_embedded_set_fom_url_policy(_rti, kind, lend(toUtf8(policy.directoryPath())), failure.out()),
            failure);
   }

   FomUrlPolicy EmbeddedRti::fomUrlPolicy() const
   {
      CoreBuffer failure;
      CoreBuffer directory;
      std::int32_t kind = 0;
      check(mrti_embedded_fom_url_policy(_rti, &kind, directory.out(), failure.out()), failure);
      if (kind != MRTI_FOM_URLS_DIRECTORY) {
         return kind == MRTI_FOM_URLS_REFUSED ? FomUrlPolicy::refused() : FomUrlPolicy::unrestricted();
      }
      Octets const path = directory.octets();
      return FomUrlPolicy::directory(fromUtf8(reinterpret_cast<char const*>(path.data), path.size));
   }

   void EmbeddedRti::setFomUrlTimeout(std::chrono::duration<double> timeout)
   {
      if (!(timeout.count() >= 0)) {
         throw std::invalid_argument("the time limit is negative");
      }
      CoreBuffer failure;
      check(mrti_embedded_set_fom_url_timeout(_rti, timeout.count(), failure.out()), failure);
   }

   std::chrono::duration<double> EmbeddedRti::fomUrlTimeout() const
   {
      CoreBuffer failure;
      double seconds = 0;
      check(mrti_embedded_fom_url_timeout(_rti, &seconds, failure.out()), failure);
      return std::chrono::duration<double>(seconds);
   }

   // ---- Ambassador.h ----

   void closeConnection(rti1516_2025::RTIambassador& ambassador)
   {
      Ambassador* const own = dynamic_cast<Ambassador*>(&ambassador);
      if (own == nullptr) {
         throw std::invalid_argument("not an RTI ambassador of this library");
      }
      own->close();
   }

   bool isConnected(rti1516_2025::RTIambassador const& ambassador)
   {
      Ambassador const* const own = dynamic_cast<Ambassador const*>(&ambassador);
      if (own == nullptr) {
         throw std::invalid_argument("not an RTI ambassador of this library");
      }
      return own->isConnected();
   }
}
