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

BOOST_AUTO_TEST_CASE(testMapFileEvents) {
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