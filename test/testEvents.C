// SPDX-FileCopyrightText: Helmholtz-Zentrum Dresden-Rossendorf, FWKE, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later
/*
 * testEvents.C
 *
 *  Created on: Nov 19, 2026
 *      Author: Klaus Zenker (HZDR)
 */

#include <ChimeraTK/AccessMode.h>
#define BOOST_TEST_DYN_LINK
#define BOOST_TEST_MODULE ServerTest

#include <boost/filesystem.hpp>
#include <boost/test/unit_test.hpp>
using namespace boost::unit_test_framework;

#include "ChimeraTK/Device.h"
#include "ChimeraTK/Void.h"
#include "DummyServer.h"

struct EventTestFixture {
  explicit EventTestFixture(std::string mapString = "") : mapString(mapString) {
    BOOST_TEST_MESSAGE("Setting up EventTestFixture");
    dummy.start();
    BOOST_CHECK_EQUAL(true, dummy.checkConnection(ServerState::On));
    d = std::make_shared<ChimeraTK::Device>(std::string("(opcua:localhost?port=") +
        std::to_string(dummy.server.getPort()) + std::string("&map=opcua_map_xml.map") + mapString + std::string(")"));
  }

  ~EventTestFixture() {
    BOOST_TEST_MESSAGE("Tearing down EventTestFixture");
    d->close();
  }
  ThreadedOPCUAServer dummy;
  std::shared_ptr<ChimeraTK::Device> d;
  std::string mapString;

  std::shared_ptr<ChimeraTK::VoidRegisterAccessor> regEventCTK;
  std::shared_ptr<ChimeraTK::TwoDRegisterAccessor<int32_t>> regDataFieldInt32;
  std::shared_ptr<ChimeraTK::TwoDRegisterAccessor<double>> regDataFieldDouble;

  void reset() {
    d->close();
    d.reset();
    regEventCTK.reset();
    regDataFieldInt32.reset();
    regDataFieldDouble.reset();
    d = std::make_shared<ChimeraTK::Device>(std::string("(opcua:localhost?port=") +
        std::to_string(dummy.server.getPort()) + std::string("&map=opcua_map_xml.map") + mapString + std::string(")"));
  }

  void createRegisters() {
    regEventCTK = std::make_shared<ChimeraTK::VoidRegisterAccessor>(
        d->getVoidRegisterAccessor("Dummy/events/arbitraryEventWithData", {ChimeraTK::AccessMode::wait_for_new_data}));
    regDataFieldInt32 = std::make_shared<ChimeraTK::TwoDRegisterAccessor<int32_t>>(d->getTwoDRegisterAccessor<int32_t>(
        "Dummy/events/DataFieldInt32", 0, 0, {ChimeraTK::AccessMode::wait_for_new_data}));
    regDataFieldDouble = std::make_shared<ChimeraTK::TwoDRegisterAccessor<double>>(d->getTwoDRegisterAccessor<double>(
        "Dummy/events/DataFieldDouble", 0, 0, {ChimeraTK::AccessMode::wait_for_new_data}));
  }
  void runTest() {
    BOOST_CHECK_EQUAL(true, d->isFunctional());
    BOOST_CHECK_EQUAL(true, d->isOpened());

    // initial value
    BOOST_CHECK_NO_THROW(regDataFieldInt32->read());
    BOOST_CHECK_NO_THROW(regDataFieldDouble->read());
    BOOST_CHECK_NO_THROW(regEventCTK->read());
    BOOST_CHECK_EQUAL(regDataFieldInt32->dataValidity(), ChimeraTK::DataValidity::faulty);
    BOOST_CHECK_EQUAL(regDataFieldDouble->dataValidity(), ChimeraTK::DataValidity::faulty);
    BOOST_CHECK_EQUAL(regEventCTK->dataValidity(), ChimeraTK::DataValidity::faulty);
    BOOST_CHECK_EQUAL(regDataFieldInt32->operator[](0).operator[](0), 0);
    BOOST_CHECK_EQUAL(regDataFieldDouble->operator[](0).operator[](0), 0.0);
    dummy.server.fireEvent(100, 1, "Dummy/events/arbitraryEventWithData");
    BOOST_CHECK_NO_THROW(regEventCTK->read());
    BOOST_CHECK_NO_THROW(regDataFieldInt32->read());
    BOOST_CHECK_NO_THROW(regDataFieldDouble->read());
    BOOST_CHECK_EQUAL(regDataFieldInt32->dataValidity(), ChimeraTK::DataValidity::ok);
    BOOST_CHECK_EQUAL(regDataFieldDouble->dataValidity(), ChimeraTK::DataValidity::ok);
    BOOST_CHECK_EQUAL(regEventCTK->dataValidity(), ChimeraTK::DataValidity::ok);
    BOOST_CHECK_EQUAL(regDataFieldInt32->operator[](0).operator[](0), 42);
    BOOST_CHECK_EQUAL(regDataFieldDouble->operator[](0).operator[](0), 42.0);
  }
};

BOOST_AUTO_TEST_CASE(testMapFileEvents) {
  BOOST_TEST_MESSAGE("Running test testMapFileEvents");
  ThreadedOPCUAServer dummy;
  dummy.start();
  BOOST_CHECK_EQUAL(true, dummy.checkConnection(ServerState::On));
  std::stringstream ss;
  ss << "(opcua:localhost?port=" << dummy.server.getPort() << "&map=opcua_map_xml.map)";
  ChimeraTK::Device d(ss.str());
  d.open();
  d.activateAsyncRead();
  BOOST_CHECK_EQUAL(true, d.isFunctional());
  BOOST_CHECK_EQUAL(true, d.isOpened());
  auto regEventCTK = d.getVoidRegisterAccessor("Dummy/events/ctkEvent", {ChimeraTK::AccessMode::wait_for_new_data});
  // initial value
  BOOST_CHECK_NO_THROW(regEventCTK.read());
  dummy.server.fireEvent(100, 1, "Dummy/events/ctkEvent");
  BOOST_CHECK_NO_THROW(regEventCTK.read());
  auto regEvent = d.getVoidRegisterAccessor("Dummy/events/arbitraryEvent", {ChimeraTK::AccessMode::wait_for_new_data});
  // initial value
  BOOST_CHECK_NO_THROW(regEvent.read());
  dummy.server.fireEvent(100, 1, "Dummy/events/arbitraryEvent");
  BOOST_CHECK_NO_THROW(regEvent.read());
  // check user type bool
  auto regEventBool = d.getTwoDRegisterAccessor<ChimeraTK::Boolean>(
      "Dummy/events/ctkEvent", 0, 0, {ChimeraTK::AccessMode::wait_for_new_data});
  // initial value
  BOOST_CHECK_NO_THROW(regEventBool.read());
  dummy.server.fireEvent(100, 1, "Dummy/events/ctkEvent");
  BOOST_CHECK_NO_THROW(regEventBool.read());
}

BOOST_AUTO_TEST_CASE(testMapFileEventsRequireWaitForNewData) {
  BOOST_TEST_MESSAGE("Running test testMapFileEventsRequireWaitForNewData");
  ThreadedOPCUAServer dummy;
  dummy.start();
  BOOST_CHECK_EQUAL(true, dummy.checkConnection(ServerState::On));
  std::stringstream ss;
  ss << "(opcua:localhost?port=" << dummy.server.getPort() << "&map=opcua_map_xml.map)";
  ChimeraTK::Device d(ss.str());
  d.open();
  d.activateAsyncRead();
  BOOST_CHECK_EQUAL(true, d.isFunctional());
  BOOST_CHECK_EQUAL(true, d.isOpened());
  BOOST_CHECK_THROW(static_cast<void>(d.getVoidRegisterAccessor("Dummy/events/ctkEvent")), ChimeraTK::logic_error);
}

BOOST_AUTO_TEST_CASE(testMapFileEventsUserType) {
  BOOST_TEST_MESSAGE("Running test testMapFileEventsUserType");
  ThreadedOPCUAServer dummy;
  dummy.start();
  BOOST_CHECK_EQUAL(true, dummy.checkConnection(ServerState::On));
  std::stringstream ss;
  ss << "(opcua:localhost?port=" << dummy.server.getPort() << "&map=opcua_map_xml.map)";
  ChimeraTK::Device d(ss.str());
  d.open();
  d.activateAsyncRead();
  BOOST_CHECK_EQUAL(true, d.isFunctional());
  BOOST_CHECK_EQUAL(true, d.isOpened());
  auto regEventBool = d.getTwoDRegisterAccessor<ChimeraTK::Boolean>(
      "Dummy/events/ctkEvent", 0, 0, {ChimeraTK::AccessMode::wait_for_new_data});
  // initial value
  BOOST_CHECK_NO_THROW(regEventBool.read());
  dummy.server.fireEvent(100, 1, "Dummy/events/ctkEvent");
  BOOST_CHECK_NO_THROW(regEventBool.read());
}

BOOST_AUTO_TEST_CASE(testMapFileEventsForwardInitialValue) {
  BOOST_TEST_MESSAGE("Running test testMapFileEventsForwardInitialValue");
  ThreadedOPCUAServer dummy;
  dummy.start();
  BOOST_CHECK_EQUAL(true, dummy.checkConnection(ServerState::On));
  std::stringstream ss;
  ss << "(opcua:localhost?port=" << dummy.server.getPort() << "&map=opcua_map_xml.map)";
  ChimeraTK::Device d(ss.str());
  d.open();
  d.activateAsyncRead();
  BOOST_CHECK_EQUAL(true, d.isFunctional());
  BOOST_CHECK_EQUAL(true, d.isOpened());
  auto regEventCTK = d.getVoidRegisterAccessor("Dummy/events/ctkEvent", {ChimeraTK::AccessMode::wait_for_new_data});
  // initial value
  BOOST_CHECK_NO_THROW(regEventCTK.read());
  dummy.server.fireEvent(100, 1, "Dummy/events/ctkEvent");
  BOOST_CHECK_NO_THROW(regEventCTK.read());
  // Another accessor for the same event to check if initial value is forwarded to new accessors
  auto regEventBool = d.getTwoDRegisterAccessor<ChimeraTK::Boolean>(
      "Dummy/events/ctkEvent", 0, 0, {ChimeraTK::AccessMode::wait_for_new_data});
  // initial value
  BOOST_CHECK_NO_THROW(regEventBool.read());
  dummy.server.fireEvent(100, 1, "Dummy/events/ctkEvent");
  BOOST_CHECK_NO_THROW(regEventBool.read());
}

BOOST_AUTO_TEST_CASE(testMapFileEventsDataFields_A) {
  BOOST_TEST_MESSAGE("Running test testMapFileEventsDataFields (open device, activateAsyncRead, create accessors)");
  EventTestFixture fixture("");
  fixture.d->open();
  fixture.d->activateAsyncRead();
  fixture.createRegisters();
  fixture.runTest();
}

BOOST_AUTO_TEST_CASE(testMapFileEventsDataFields_B) {
  BOOST_TEST_MESSAGE("Running test testMapFileEventsDataFields (open device, create accessors, activateAsyncRead)");
  EventTestFixture fixture("");
  fixture.d->open();
  fixture.createRegisters();
  fixture.d->activateAsyncRead();
  fixture.runTest();
}

BOOST_AUTO_TEST_CASE(testMapFileEventsDataFields_C) {
  BOOST_TEST_MESSAGE("Running test testMapFileEventsDataFields (create accessors, open device, activateAsyncRead)");
  EventTestFixture fixture("");
  fixture.createRegisters();
  fixture.d->open();
  fixture.d->activateAsyncRead();
  fixture.runTest();
}

BOOST_AUTO_TEST_CASE(testMapFileEventsDataFields_D) {
  BOOST_TEST_MESSAGE(
      "Running test testMapFileEventsDataFields (create accessors, open device, activateAsyncRead) with cache file");
  // Delete the cache file if it exists
  if(boost::filesystem::exists("dummy_cache.xml")) {
    boost::filesystem::remove("dummy_cache.xml");
  }
  EventTestFixture fixture("&cacheFile=dummy_cache.xml");
  fixture.createRegisters();
  fixture.d->open();
  fixture.d->activateAsyncRead();
  fixture.runTest();

  fixture.reset();
  fixture.createRegisters();
  fixture.d->open();
  fixture.d->activateAsyncRead();
  fixture.runTest();
}
