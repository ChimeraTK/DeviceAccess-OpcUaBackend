// SPDX-FileCopyrightText: Helmholtz-Zentrum Dresden-Rossendorf, FWKE, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later
/*
 * testCatalogueCache.C
 *
 *  Created on: Sep 19, 2025
 *      Author: Klaus Zenker (HZDR)
 */
#define BOOST_TEST_DYN_LINK
#define BOOST_TEST_MODULE ServerTest

#include <boost/filesystem.hpp>
#include <boost/test/unit_test.hpp>
using namespace boost::unit_test_framework;

#include "CatalogueCache.h"
#include "ChimeraTK/Device.h"
#include "DummyServer.h"

BOOST_AUTO_TEST_CASE(testReading) {
  BOOST_TEST_MESSAGE("Running test testReading");
  auto cat = ChimeraTK::Cache::readCatalogue("opcua_cache.xml");
  BOOST_CHECK_EQUAL(cat.getNumberOfRegisters(), 7);
}

BOOST_AUTO_TEST_CASE(testCatalogueGeneration) {
  BOOST_TEST_MESSAGE("Running test testCatalogueGeneration");
  // Delete the cache file if it exists
  if(boost::filesystem::exists("dummy_cache.xml")) {
    boost::filesystem::remove("dummy_cache.xml");
  }
  ThreadedOPCUAServer dummy;
  dummy.start();
  BOOST_CHECK_EQUAL(true, dummy.checkConnection(ServerState::On));
  std::stringstream ss;
  ss << "(opcua:localhost?port=" << dummy.server.getPort() << "&map=opcua_map_xml.map&cacheFile=dummy_cache.xml)";
  ChimeraTK::Device d(ss.str());
  BOOST_CHECK_NO_THROW(d.open());
  d.activateAsyncRead();
  auto catalogue = d.getRegisterCatalogue();
  BOOST_CHECK_EQUAL(catalogue.getNumberOfRegisters(), 10);
  BOOST_CHECK_NO_THROW(d.close());
  // Check if the cache file was created
  BOOST_CHECK_EQUAL(boost::filesystem::exists("dummy_cache.xml"), true);
  BOOST_CHECK_NO_THROW(d.open());
  d.activateAsyncRead();
  auto catalogue2 = d.getRegisterCatalogue();
  BOOST_CHECK_EQUAL(catalogue2.getNumberOfRegisters(), 10);
  BOOST_CHECK_NO_THROW(d.close());
}