// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "core/fom_modules.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <memory>

#include <sys/stat.h>
#include <sys/types.h>

#include <RTI/Exception.h>

#include "foundation/text.h"

namespace microrti
{
   namespace internal
   {
      using namespace rti1516_2025;

      namespace
      {
         // Why a module could not be made ready.
         struct Unreadable
         {
            // True when the file was opened and reading it failed.
            bool reading;
            std::wstring message;
         };

         bool isLetter(char c)
         {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
         }

         // The scheme in lower case, empty for a path. One letter before a colon is a drive.
         std::string schemeOf(std::string const& designator)
         {
            std::size_t const colon = designator.find(':');
            if (colon == std::string::npos || colon < 2 || !isLetter(designator[0])) {
               return std::string();
            }
            std::string scheme;
            for (std::size_t i = 0; i < colon; ++i) {
               char const c = designator[i];
               if (!isLetter(c) && !(c >= '0' && c <= '9') && c != '+' && c != '-' && c != '.') {
                  return std::string();
               }
               scheme += c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
            }
            return scheme;
         }

         int hexDigit(char c)
         {
            return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10
                                               : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                                                      : -1;
         }

         struct CloseFile
         {
            void operator()(std::FILE* file) const
            {
               std::fclose(file);
            }
         };
         typedef std::unique_ptr<std::FILE, CloseFile> File;

         // A name of the file system is UTF-8 here and becomes what the system wants.
         File open(std::string const& path, bool& directory)
         {
            directory = false;
#ifdef _WIN32
            std::wstring const name = fromUtf8(path);
            struct _stat64 status;
            if (_wstat64(name.c_str(), &status) == 0 && (status.st_mode & _S_IFDIR) != 0) {
               directory = true;
               return File();
            }
            std::FILE* file = nullptr;
            errno_t const error = _wfopen_s(&file, name.c_str(), L"rb");
            if (error != 0) {
               errno = error;
               return File();
            }
            return File(file);
#else
            struct stat status;
            if (::stat(path.c_str(), &status) == 0 && S_ISDIR(status.st_mode)) {
               directory = true;
               return File();
            }
            return File(std::fopen(path.c_str(), "rb"));
#endif
         }

         std::wstring systemError(int number)
         {
#ifdef _WIN32
            char text[128] = "";
            strerror_s(text, sizeof text, number);
            return fromUtf8(text);
#else
            return fromUtf8(std::strerror(number));
#endif
         }

         std::string lastPart(std::string const& path)
         {
#ifdef _WIN32
            std::size_t const separator = path.find_last_of("/\\:");
#else
            std::size_t const separator = path.rfind('/');
#endif
            return separator == std::string::npos ? path : path.substr(separator + 1);
         }

         FomModule readFile(std::wstring const& designator, std::string const& path)
         {
            if (path.empty() || path.find('\0') != std::string::npos) {
               throw Unreadable{false, L"\"" + designator + L"\" names no file"};
            }
            bool directory = false;
            errno = 0;
            File const file = open(path, directory);
            if (directory) {
               throw Unreadable{false, designator + L": is a directory"};
            }
            if (!file) {
               throw Unreadable{false, designator + L": " + systemError(errno)};
            }
            FomModule module;
            module.name = fromUtf8(lastPart(path));
            char block[16384];
            std::size_t count;
            while ((count = std::fread(block, 1, sizeof block, file.get())) != 0) {
               module.content.append(block, count);
            }
            if (std::ferror(file.get()) != 0) {
               throw Unreadable{true, designator + L": " + systemError(errno)};
            }
            return module;
         }

         FomModule resolve(std::wstring const& designator)
         {
            std::string const text = toUtf8(designator);
            std::string const scheme = schemeOf(text);
            if (scheme.empty()) {
               return readFile(designator, text);
            }
            if (scheme == "file") {
               std::string path;
               std::string reason;
               if (!pathOfFileUri(text, path, reason)) {
                  throw Unreadable{false, designator + L": " + fromUtf8(reason)};
               }
               return readFile(designator, path);
            }
            FomModule module;
            module.url = designator;
            return module;
         }

         bool isArchive(std::string const& content)
         {
            return content.compare(0, 4, "PK\3\4", 4) == 0;
         }
      }

      bool pathOfFileUri(std::string const& uri, std::string& path, std::string& reason)
      {
         // What follows "file:". A relative one, as in file:Chat.xml, is a path of the current directory.
         std::string rest = uri.substr(uri.find(':') + 1);
         std::string host;
         if (rest.compare(0, 2, "//") == 0) {
            std::size_t const slash = rest.find('/', 2);
            host = rest.substr(2, slash == std::string::npos ? std::string::npos : slash - 2);
            rest = slash == std::string::npos ? std::string() : rest.substr(slash);
         }
         if (rest.find_first_of("?#") != std::string::npos) {
            reason = "a file URI has neither a query nor a fragment; write %3F and %23 for ? and #";
            return false;
         }
         path.clear();
         for (std::size_t i = 0; i < rest.size(); ++i) {
            if (rest[i] != '%') {
               path += rest[i];
               continue;
            }
            int const high = i + 2 < rest.size() ? hexDigit(rest[i + 1]) : -1;
            int const low = i + 2 < rest.size() ? hexDigit(rest[i + 2]) : -1;
            if (high < 0 || low < 0) {
               reason = "malformed escape in a file URI";
               return false;
            }
            path += static_cast<char>(high * 16 + low);
            i += 2;
         }
         bool const local = host.empty() || host == "localhost";
#ifdef _WIN32
         if (!local) {
            path = "//" + host + path;
         } else if (path.size() >= 3 && path[0] == '/' && isLetter(path[1]) && path[2] == ':') {
            // file:///C:/foms/Chat.xml
            path.erase(0, 1);
         }
#else
         if (!local) {
            reason = "a file URI that names another host";
            return false;
         }
#endif
         return true;
      }

      FomModule readFomModule(std::wstring const& designator)
      {
         try {
            return resolve(designator);
         } catch (Unreadable const& failure) {
            if (failure.reading) {
               throw ErrorReadingFOM(failure.message);
            }
            throw CouldNotOpenFOM(failure.message);
         }
      }

      std::vector<FomModule> readFomModules(std::vector<std::wstring> const& designators)
      {
         std::vector<FomModule> modules;
         modules.reserve(designators.size());
         for (std::wstring const& designator : designators) {
            modules.push_back(readFomModule(designator));
         }
         return modules;
      }

      FomModule readMimModule(std::wstring const& designator)
      {
         // The one name that is no designator (4.5.5). Sent as a file, only an RTI that looks at the names of
         // files would notice.
         if (designator == L"HLAstandardMIM") {
            throw DesignatorIsHLAstandardMIM(L"HLAstandardMIM is the MIM the RTI provides; it cannot be given");
         }
         try {
            return resolve(designator);
         } catch (Unreadable const& failure) {
            if (failure.reading) {
               throw ErrorReadingMIM(failure.message);
            }
            throw CouldNotOpenMIM(failure.message);
         }
      }

      void writeFomModule(Writer& writer, int field, FomModule const& module)
      {
         std::size_t const message = writer.begin(field);
         if (!module.url.empty()) {
            writer.presentText(3, module.url);
         } else if (isArchive(module.content)) {
            writer.presentOctets(2, Octets(module.content));
         } else {
            std::size_t const file = writer.begin(1);
            writer.text(1, module.name);
            writer.octets(2, Octets(module.content));
            writer.end(file);
         }
         writer.end(message);
      }

      void writeFomModules(Writer& writer, int field, std::vector<FomModule> const& modules)
      {
         std::size_t const set = writer.begin(field);
         writeFomModuleSet(writer, modules);
         writer.end(set);
      }

      void writeFomModuleSet(Writer& writer, std::vector<FomModule> const& modules)
      {
         for (FomModule const& module : modules) {
            writeFomModule(writer, 1, module);
         }
      }

      std::size_t sizeOf(FomModule const& module)
      {
         return 64 + 4 * (module.name.size() + module.url.size()) + module.content.size();
      }

      std::size_t sizeOf(std::vector<FomModule> const& modules)
      {
         std::size_t size = 64;
         for (FomModule const& module : modules) {
            size += sizeOf(module);
         }
         return size;
      }
   }
}
