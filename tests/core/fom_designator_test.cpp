// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// What names a FOM module or a MIM (12.12.5): a path, a `file:` URI, a URL the RTI reads.

#include <MicroRTI/EmbeddedRti.h>
#include <RTI/encoding/BasicDataElements.h>

#include "core/federate.h"
#include "core/system.h"

using namespace tests;
using microrti::EmbeddedRti;
using microrti::FomUrlPolicy;

namespace
{
   std::string const FLEET = std::string(MICRORTI_TEST_FOMS) + "/Fleet.xml";

   std::string escaped(std::string const& path)
   {
      static char const* const digits = "0123456789ABCDEF";
      std::string uri;
      for (char const c : path) {
         unsigned char const octet = static_cast<unsigned char>(c);
         bool const plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                            std::string("/:._-").find(c) != std::string::npos;
         if (plain) {
            uri += c;
         } else {
            uri += '%';
            uri += digits[octet >> 4];
            uri += digits[octet & 15];
         }
      }
      return uri;
   }

   // The URI of an absolute path; one that starts with a drive gets a slash before it.
   std::string fileUri(std::string const& path)
   {
      return (path[0] == '/' ? "file://" : "file:///") + escaped(path);
   }

   // An RTI, and a federate connected to it.
   struct Fixture
   {
      Events events;
      EmbeddedRti embedded;
      std::unique_ptr<RTIambassador> rti;

      Fixture() : rti(embedded.createRTIambassador())
      {
         rti->connect(events, HLA_EVOKED);
      }

      // Whether a federation execution of this module knows the classes of the fleet.
      bool makesTheFleet(std::string const& designator)
      {
         rti->createFederationExecution(L"Designated", wide(designator));
         rti->joinFederationExecution(L"test", L"Designated");
         bool const known = rti->getObjectClassName(rti->getObjectClassHandle(L"Vehicle.Truck")) ==
                            L"HLAobjectRoot.Vehicle.Truck";
         rti->resignFederationExecution(NO_ACTION);
         rti->destroyFederationExecution(L"Designated");
         return known;
      }

      std::wstring refusal(std::string const& designator)
      {
         try {
            rti->createFederationExecution(L"Refused", wide(designator));
         } catch (CouldNotOpenFOM const& exception) {
            return exception.what();
         }
         return L"";
      }
   };
}

TEST_CASE_FIXTURE(Fixture, "a path or a file URI names a file of the federate")
{
   // The RTI reads no URL at all: the library reads the files itself and sends their content.
   embedded.setFomUrlPolicy(FomUrlPolicy::refused());
   CHECK(makesTheFleet(FLEET));
   CHECK(makesTheFleet(fileUri(FLEET)));
   std::string const uri = fileUri(FLEET);
   CHECK(makesTheFleet("FILE" + uri.substr(4)));
   CHECK(makesTheFleet("file://localhost" + uri.substr(7)));
   CHECK(makesTheFleet("file:" + uri.substr(7)));

   // Every Create and Join takes the same designators.
   std::vector<std::wstring> const modules{wide(FLEET), wide(uri)};
   rti->createFederationExecution(L"Modules", modules);
   rti->joinFederationExecution(L"test", L"Modules", modules);
   rti->resignFederationExecution(NO_ACTION);
   rti->joinFederationExecution(L"named", L"test", L"Modules", modules);
   rti->resignFederationExecution(NO_ACTION);
   rti->destroyFederationExecution(L"Modules");
   rti->createFederationExecution(L"Timed", wide(FLEET), L"HLAinteger64Time");
   rti->joinFederationExecution(L"test", L"Timed");
   CHECK(rti->getTimeFactory()->getName() == L"HLAinteger64Time");
}

TEST_CASE_FIXTURE(Fixture, "a file has any name, escaped in a URI")
{
   Directory directory;
   embedded.setFomUrlPolicy(FomUrlPolicy::refused());
   // A space, two characters outside ASCII, one outside the first plane, and those with a meaning in a URI.
   for (std::string const name :
        {"with space.xml", "fl\xC3\xA9te \xE8\x88\xB9.xml", "\xF0\x9F\x9A\x9A.xml", "100% #1.xml"}) {
      CAPTURE(name);
      std::string const path = directory.write(name, contentOf(FLEET));
      CHECK(makesTheFleet(path));
      CHECK(makesTheFleet(fileUri(path)));
   }
   // Not escaped, these end the path of a URI: the file they would name is not the one meant.
   CHECK(refusal("file://" + directory.path() + "/100%25 #1.xml").find(L"fragment") != std::wstring::npos);
   CHECK(refusal("file://" + directory.path() + "/Fleet.xml?x").find(L"query") != std::wstring::npos);
   CHECK(refusal("file://" + directory.path() + "/100% %231.xml").find(L"escape") != std::wstring::npos);
   CHECK(refusal("file://" + directory.path() + "/100%2").find(L"escape") != std::wstring::npos);
#ifndef _WIN32
   CHECK(refusal("file://elsewhere.example/Fleet.xml").find(L"another host") != std::wstring::npos);
#endif
}

TEST_CASE_FIXTURE(Fixture, "a module that cannot be read is reported")
{
   Directory directory;
   std::string const missing = directory.path() + "/Missing.xml";
   CHECK(refusal(missing).find(L"Missing.xml") != std::wstring::npos);
   CHECK(refusal(fileUri(missing)).find(L"Missing.xml") != std::wstring::npos);
   CHECK(refusal(directory.path()).find(L"directory") != std::wstring::npos);
   CHECK_THROWS_AS(rti->createFederationExecution(L"No", L""), CouldNotOpenFOM);
   CHECK_THROWS_AS(rti->createFederationExecution(L"No", std::wstring(L"Fleet\0.xml", 10)), CouldNotOpenFOM);
   CHECK_THROWS_AS(rti->createFederationExecution(L"No", std::vector<std::wstring>{wide(FLEET), wide(missing)}),
                   CouldNotOpenFOM);
   // Of a MIM and a FOM module that both cannot be read, the MIM is reported (4.5.5).
   CHECK_THROWS_AS(rti->createFederationExecutionWithMIM(L"No", {wide(missing)}, wide(missing)), CouldNotOpenMIM);
   CHECK_THROWS_AS(rti->createFederationExecutionWithMIM(L"No", {wide(missing)}, wide(FLEET)), CouldNotOpenFOM);
   CHECK_THROWS_AS(rti->createFederationExecutionWithMIM(L"No", {wide(FLEET)}, L"HLAstandardMIM"),
                   DesignatorIsHLAstandardMIM);
   rti->createFederationExecution(L"Joined", wide(FLEET));
   std::vector<std::wstring> const additional{wide(missing)};
   CHECK_THROWS_AS(rti->joinFederationExecution(L"test", L"Joined", additional), CouldNotOpenFOM);
   // A file that is no FOM module is read and sent: the RTI judges it, not the library.
   std::string const notes = directory.write("Notes.xml", "not a module");
   CHECK_THROWS_AS(rti->createFederationExecution(L"No", wide(notes)), ErrorReadingFOM);
   CHECK_THROWS_AS(rti->createFederationExecutionWithMIM(L"No", {wide(FLEET)}, wide(notes)), ErrorReadingMIM);
}

TEST_CASE_FIXTURE(Fixture, "a ZIP archive is sent as a compressed module")
{
   Directory directory;
   CHECK(makesTheFleet(directory.write("Fleet.zip", zipOf("Fleet.xml", contentOf(FLEET)))));
   // What tells is the content, not the name.
   CHECK(makesTheFleet(directory.write("Fleet.xml", zipOf("Fleet.xml", contentOf(FLEET)))));
}

TEST_CASE_FIXTURE(Fixture, "a federation execution has the MIM of the federate")
{
   // The standard MIM, as the RTI reports it (11.4.2), with an object class more next to those of the MOM.
   Federate asking(embedded.createRTIambassador(), HLA_EVOKED);
   asking.rti->connect(asking.events, HLA_EVOKED);
   asking.rti->createFederationExecution(L"Standard MIM", wide(FLEET));
   asking.rti->joinFederationExecution(L"test", L"Standard MIM");
   std::string const manager = "HLAinteractionRoot.HLAmanager.HLAfederation.";
   InteractionClassHandle const request =
      asking.rti->getInteractionClassHandle(wide(manager + "HLArequest.HLArequestMIMdata"));
   InteractionClassHandle const report =
      asking.rti->getInteractionClassHandle(wide(manager + "HLAreport.HLAreportMIMdata"));
   asking.rti->publishInteractionClass(request);
   asking.rti->subscribeInteractionClass(report);
   asking.rti->sendInteraction(request, ParameterHandleValueMap(), VariableLengthData());
   Event const reported = asking.await("receiveInteraction");
   HLAunicodeString data;
   data.decode(reported.parameters.at(asking.rti->getParameterHandle(report, L"HLAMIMdata")));
   std::string mim = narrow(data.get());
   std::size_t const start = mim.rfind("<objectClass>", mim.find("<name>HLAmanager</name>"));
   REQUIRE(start != std::string::npos);
   mim.insert(start, "<objectClass><name>OurMimOnly</name><sharing>Neither</sharing></objectClass>\n");

   Directory directory;
   std::string const path = directory.write("Our MIM.xml", mim);
   rti->createFederationExecutionWithMIM(L"Our MIM", {wide(FLEET)}, wide(path));
   rti->joinFederationExecution(L"test", L"Our MIM");
   CHECK(rti->getObjectClassName(rti->getObjectClassHandle(L"OurMimOnly")) == L"HLAobjectRoot.OurMimOnly");
   CHECK(rti->getObjectClassHandle(L"HLAmanager.HLAfederate").isValid());
   CHECK(rti->getObjectClassHandle(L"Vehicle.Truck").isValid());
   CHECK_THROWS_AS(asking.rti->getObjectClassHandle(L"OurMimOnly"), NameNotFound);
   rti->resignFederationExecution(NO_ACTION);
   rti->createFederationExecutionWithMIM(L"Our MIM and time", {wide(FLEET)}, wide(fileUri(path)),
                                         L"HLAinteger64Time");
   rti->joinFederationExecution(L"test", L"Our MIM and time");
   CHECK(rti->getObjectClassHandle(L"OurMimOnly").isValid());
   CHECK(rti->getTimeFactory()->getName() == L"HLAinteger64Time");
   rti->resignFederationExecution(NO_ACTION);
   // A FOM module is no MIM: it lacks what the standard MIM defines.
   CHECK_THROWS_AS(rti->createFederationExecutionWithMIM(L"No", {wide(FLEET)}, wide(FLEET)), InvalidMIM);
   // The API documents this exception for the Create without a MIM only: here it is named by the RTIinternalError.
   CHECK_THROWS_AS(rti->createFederationExecution(L"No", wide(FLEET), L"NoSuchTime"),
                   CouldNotCreateLogicalTimeFactory);
   try {
      rti->createFederationExecutionWithMIM(L"No", {wide(FLEET)}, wide(path), L"NoSuchTime");
      FAIL("the logical time implementation does not exist");
   } catch (RTIinternalError const& error) {
      CHECK(error.what().find(L"CouldNotCreateLogicalTimeFactory") != std::wstring::npos);
   }
}

TEST_CASE_FIXTURE(Fixture, "a module given to Join extends the FOM of the federation execution")
{
   Directory directory;
   std::string module = contentOf(FLEET);
   module.replace(module.find("<name>Vehicle</name>"), 20, "<name>Submarine</name>");
   std::vector<std::wstring> const additional{wide(directory.write("Submarine.xml", module))};
   rti->createFederationExecution(L"Extended", wide(FLEET));
   rti->joinFederationExecution(L"test", L"Extended", additional);
   CHECK(rti->getObjectClassHandle(L"Submarine").isValid());
   CHECK(rti->getObjectClassHandle(L"Vehicle").isValid());
}

TEST_CASE_FIXTURE(Fixture, "a URL is read by the RTI, whose policy decides")
{
   HttpServer const server({{"/foms/Fleet.xml", contentOf(FLEET)}});
   std::string const url = server.url("/foms/Fleet.xml");
   CHECK(makesTheFleet(url));
   int const read = server.requests();
   CHECK(read > 0);
   CHECK_FALSE(refusal(server.url("/foms/Missing.xml")).empty());
   CHECK(server.requests() > read);
   embedded.setFomUrlPolicy(FomUrlPolicy::refused());
   int const before = server.requests();
   CHECK_FALSE(refusal(url).empty());
   CHECK_THROWS_AS(rti->createFederationExecutionWithMIM(L"No", {wide(FLEET)}, wide(url)), CouldNotOpenMIM);
   embedded.setFomUrlPolicy(FomUrlPolicy::directory(wide(MICRORTI_TEST_FOMS)));
   CHECK_FALSE(refusal(url).empty());
   CHECK(server.requests() == before);
   embedded.setFomUrlPolicy(FomUrlPolicy::unrestricted());
   CHECK(makesTheFleet(url));
   // A URL of a scheme the RTI does not read is refused by the RTI.
   CHECK_FALSE(refusal("gopher://127.0.0.1/Fleet.xml").empty());
}
