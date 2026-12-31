// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// An RTI inside the process, for tests, demonstrations and simulation campaigns that need no server. An
// extension of this library: the standard API has nothing like it.
#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>

#include <RTI/RTIambassador.h>
#include <RTI/SpecificConfig.h>

namespace microrti
{
   // Which FOM modules and MIMs that federates name by URL an embedded RTI reads:
   //
   // - unrestricted, the default: every `file:` URL of an absolute path the process can read, and every `http:`
   //   and `https:` URL. A federate then has the RTI read any file the process may read and any address its host
   //   may reach;
   // - refused: none; every URL is refused with CouldNotOpenFOM (CouldNotOpenMIM for a MIM);
   // - directory: only the regular files inside one directory, named by `file:` URLs, a relative one being
   //   relative to the directory. Nothing outside it is read, also through `..` or a symbolic link; `http:` and
   //   `https:` URLs are refused.
   //
   // It is about the modules the RTI reads. The RTI ambassador of this library reads the files of its own machine
   // itself and sends their content: a path or a `file:` URL given to Create or Join Federation Execution through
   // it is not concerned.
   class RTI_EXPORT FomUrlPolicy
   {
   public:
      enum Kind
      {
         UNRESTRICTED,
         REFUSED,
         DIRECTORY
      };

      static FomUrlPolicy unrestricted();
      static FomUrlPolicy refused();
      // The directory must exist when the policy is given to an RTI, which then follows its symbolic links.
      static FomUrlPolicy directory(std::wstring const& path);

      Kind kind() const;
      // Empty for the other two.
      std::wstring const& directoryPath() const;

   private:
      FomUrlPolicy(Kind kind, std::wstring const& path);

      Kind _kind;
      std::wstring _directory;
   };

   // An RTI inside this process, shared by any number of RTI ambassadors. No network is involved: a service
   // invocation is a function call.
   //
   //    microrti::EmbeddedRti rti;
   //    std::unique_ptr<rti1516_2025::RTIambassador> ambassador = rti.createRTIambassador();
   //    ambassador->connect(federateAmbassador, rti1516_2025::HLA_EVOKED);
   //
   // A federate written against the standard API alone reaches an embedded RTI by RTI address: `embedded:` names
   // shared(), and registerScheme gives any other RTI an address of its own.
   //
   // With the static libraries, elsewhere than on Windows, the program and each shared object linked to them have
   // their own shared() and their own schemes, and an object of this class serves where it was made only. To meet in
   // one RTI they take the shared libraries.
   //
   // The RTI ends once this object is destroyed and no ambassador, no connection and no address scheme uses it any
   // more. Every function raises rti1516_2025::RTIinternalError when it fails for another reason than those named
   // here.
   class RTI_EXPORT EmbeddedRti
   {
   public:
      class RTI_EXPORT Settings
      {
      public:
         // Makes the RTI require the credentials HLAplainTextPassword with this password at Connect (12.6).
         Settings& withPassword(std::wstring const& password);
         // The period of the wall-clock driven work of the RTI. Throws std::invalid_argument unless positive.
         Settings& withTickPeriod(std::chrono::duration<double> period);

      private:
         friend class EmbeddedRti;
         bool _hasPassword = false;
         std::wstring _password;
         double _tickPeriod = 0;
      };

      // A new RTI: without settings it has no password.
      EmbeddedRti();
      explicit EmbeddedRti(Settings const& settings);

      // The RTI of the address `embedded:`, made the first time it is asked for, here or by a Connect with that
      // address. It has no password and lives as long as the process, whatever happens to this object.
      static EmbeddedRti shared();

      ~EmbeddedRti();
      EmbeddedRti(EmbeddedRti&& other) noexcept;
      EmbeddedRti& operator=(EmbeddedRti&& other) noexcept;
      EmbeddedRti(EmbeddedRti const&) = delete;
      EmbeddedRti& operator=(EmbeddedRti const&) = delete;

      // A new RTI ambassador whose Connect reaches this RTI, whatever RTI address it is given. It may outlive this
      // object.
      std::unique_ptr<rti1516_2025::RTIambassador> createRTIambassador() const;

      // Registers this RTI for an address scheme, in the whole process (but see above for the static libraries):
      // afterwards the RTI address `lab:` reaches it when the scheme is `lab`, in capitals or not. The registration
      // keeps the RTI alive until unregisterScheme removes it, and replaces what the scheme reached before. Throws
      // std::invalid_argument for a text that has not the form of a scheme: a letter, then letters, digits, `+`, `-`
      // or `.`.
      void registerScheme(std::wstring const& scheme);
      // Removes that registration, and tells whether the scheme led to this RTI: one registered since for another
      // RTI stays as it is. The ambassadors connected through the scheme keep their connection.
      bool unregisterScheme(std::wstring const& scheme);

      // Which modules named by URL the RTI reads, from the next service invocation on.
      void setFomUrlPolicy(FomUrlPolicy const& policy);
      FomUrlPolicy fomUrlPolicy() const;

      // The time limit for the modules named by URL of one service invocation, all of them together. A limit under
      // a millisecond is taken as a millisecond, one over an hour as an hour. Throws std::invalid_argument for a
      // negative one.
      void setFomUrlTimeout(std::chrono::duration<double> timeout);
      std::chrono::duration<double> fomUrlTimeout() const;

   private:
      explicit EmbeddedRti(std::int64_t rti);

      std::int64_t _rti;
   };
}
