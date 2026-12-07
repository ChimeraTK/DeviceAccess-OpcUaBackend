// SPDX-FileCopyrightText: Helmholtz-Zentrum Dresden-Rossendorf, FWKE, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later
/*
 * OPC-UA-Backend.cc
 *
 *  Created on: Nov 19, 2018
 *      Author: Klaus Zenker (HZDR)
 */

#include "OPC-UA-Backend.h"

#include "CatalogueCache.h"
#include "MapFile.h"
#include "OPC-UA-BackendRegisterAccessor.h"
#include "SubscriptionManager.h"

#include <ChimeraTK/BackendFactory.h>
#include <ChimeraTK/DeviceAccessVersion.h>
#include <ChimeraTK/Exception.h>
#include <ChimeraTK/RegisterInfo.h>

#include <open62541/client_config_default.h>
#include <open62541/plugin/log_stdout.h>

#include <boost/algorithm/string.hpp>
#include <boost/make_shared.hpp>
#include <boost/tokenizer.hpp>

#include <fstream>
#include <string>

using tokenizer = boost::tokenizer<boost::char_separator<char>>;

namespace ChimeraTK {
  OpcUABackend::BackendRegisterer OpcUABackend::backendRegisterer;
  std::map<UA_Client*, OpcUABackend*> OpcUABackend::backendClients;
  UA_Logger OpcUABackend::backendLogger;

  void OpcUABackend::stateCallback(UA_Client* client, UA_SecureChannelState channelState, UA_SessionState sessionState,
      UA_StatusCode /*recoveryStatus*/) {
    if(OpcUABackend::backendClients.count(client) == 0) {
      UA_LOG_WARNING(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "No client found in the stateCallback.");
      return;
    }
    auto backend = OpcUABackend::backendClients[client];
    if(!backend || !backend->_connection) {
      UA_LOG_WARNING(
          &OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "Backend or connection is null in stateCallback.");
      return;
    }
    backend->_connection->channelState = channelState;
    backend->_connection->sessionState = sessionState;
    switch(channelState) {
      case UA_SECURECHANNELSTATE_CLOSED:
        UA_LOG_DEBUG(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "The client is disconnected");
        break;
      case UA_SECURECHANNELSTATE_HEL_SENT:
        UA_LOG_DEBUG(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "Waiting for HEL");
        break;
      case UA_SECURECHANNELSTATE_OPN_SENT:
        UA_LOG_DEBUG(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "Waiting for OPN Response");
        break;
      case UA_SECURECHANNELSTATE_OPEN:
        UA_LOG_DEBUG(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "A SecureChannel to the server is open");
        break;
      case UA_SECURECHANNELSTATE_RHE_SENT:
        UA_LOG_DEBUG(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "RHE send");
        break;
      case UA_SECURECHANNELSTATE_REVERSE_LISTENING:
        UA_LOG_DEBUG(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "SecureChannel reverse listening");
        break;
      case UA_SECURECHANNELSTATE_HEL_RECEIVED:
        UA_LOG_DEBUG(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "Hel received");
        break;
      case UA_SECURECHANNELSTATE_ACK_SENT:
        UA_LOG_DEBUG(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "Waiting for ACK");
        break;
      case UA_SECURECHANNELSTATE_ACK_RECEIVED:
        UA_LOG_DEBUG(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "ACK received");
        break;
      case UA_SECURECHANNELSTATE_CONNECTING:
        UA_LOG_DEBUG(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "SecureChannel connecting");
        break;
      case UA_SECURECHANNELSTATE_CONNECTED:
        UA_LOG_DEBUG(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "SecureChannel connected");
        break;
      case UA_SECURECHANNELSTATE_CLOSING:
        UA_LOG_DEBUG(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "Closing secure channel");
        break;
      default:
        break;
    }
    switch(sessionState) {
      case UA_SESSIONSTATE_ACTIVATED:
        UA_LOG_DEBUG(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "Session activated.");
        break;
      case UA_SESSIONSTATE_CLOSED:
        UA_LOG_DEBUG(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "Session disconnected.");
        break;
      case UA_SESSIONSTATE_CLOSING:
        UA_LOG_DEBUG(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "Session is closing...");
        break;
      case UA_SESSIONSTATE_CREATE_REQUESTED:
        UA_LOG_DEBUG(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "Session create requested.");
        break;
      case UA_SESSIONSTATE_ACTIVATE_REQUESTED:
        UA_LOG_DEBUG(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "Session activate requested.");
        break;
      case UA_SESSIONSTATE_CREATED:
        UA_LOG_DEBUG(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "Session created.");
        break;

      default:
        break;
    }
    // when closing the device this does not need to be done
    if(backend->_opened) {
      if(!backend->_connection->isConnected() && backend->_subscriptionManager) {
        if(backend->_subscriptionManager->isRunning()) {
          backend->_subscriptionManager->deactivateAllAndPushException("Client session is not open any more.");
        }
      }
    }
  }

  void OpcUABackend::inactivityCallback(UA_Client* client, UA_UInt32 subId, void* /*subContext*/) {
    if(OpcUABackend::backendClients.count(client) == 0) {
      UA_LOG_WARNING(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "No client found in inactivityCallback.");
      return;
    }
    auto backend = OpcUABackend::backendClients[client];
    if(!backend || !backend->_connection || !backend->_subscriptionManager) {
      UA_LOG_WARNING(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
          "Backend or connection is null in inactivityCallback.");
      return;
    }
    // when closing the device this does not need to be done
    if(backend->isFunctional()) {
      if(backend->_connection->isConnected() && backend->_subscriptionManager) {
        if(backend->_subscriptionManager->isRunning() && backend->_subscriptionManager->getSubscriptionID() == subId) {
          std::stringstream ss;
          ss << "No activity for subscriptions: " << subId;
          backend->_subscriptionManager->deactivateAllAndPushException(ss.str());
          /*
           *  Manually set session state to closed.
           *  When backend is recovered a new session will be created and thus the sessionState will be
           *  updated accordingly.
           */
          backend->_connection->sessionState = UA_SessionState::UA_SESSIONSTATE_CLOSED;
        }
      }
    }
  }

  OpcUABackend::OpcUABackend(const std::string& fileAddress, const std::string& username, const std::string& password,
      const std::string& mapfile, const double& subscriptionPublishingInterval, const std::string& rootNode,
      const ulong& rootNS, const uint32_t& connectionTimeout, const UA_LogLevel& logLevel,
      const std::string& certificate, const std::string& privateKey, const bool& trustAny,
      const std::string& trustListFolder, const std::string& revocationListFolder, const std::string& cacheFile)
  : _subscriptionManager(nullptr), _catalogue_filled(false), _mapfile(mapfile), _rootNode(rootNode), _rootNS(rootNS) {
    backendLogger = UA_Log_Stdout_withLevel(logLevel);
    _connection = std::make_unique<OPCUAConnection>(fileAddress, username, password, subscriptionPublishingInterval,
        connectionTimeout, logLevel, certificate, privateKey, trustAny, trustListFolder, revocationListFolder);
    _connection->config->stateCallback = stateCallback;
    _connection->config->subscriptionInactivityCallback = inactivityCallback;

    OpcUABackend::backendClients[_connection->client.get()] = this;
    FILL_VIRTUAL_FUNCTION_TEMPLATE_VTABLE(getRegisterAccessor_impl);
    /* Registers are added before open() is called in ApplicationCore.
     * Since in the registration the catalog is needed we connect already
     * here and create the catalog.
     */
    if(cacheFile.empty()) {
      connect();
      fillCatalogue();
    }
    else {
      UA_LOG_INFO(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "Reading catalogue from cache file: %s.",
          cacheFile.c_str());
      try {
        _catalogue_mutable = Cache::readCatalogue(cacheFile);
        _catalogue_filled = true;
      }
      catch(ChimeraTK::logic_error& e) {
        UA_LOG_INFO(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
            "Failed reading catalogue from cache file: %s. Will try to browse server now...", cacheFile.c_str());
        connect();
        fillCatalogue(cacheFile);
      }
    }
  }

  OpcUABackend::~OpcUABackend() {
    if(_opened) {
      close();
    }
    //\ToDo: When removing the backend enty from the map I observed errors when shutting down e.g. the generic chimeratk server
    //       when using the backend.
    //       Not sure why - the global object should still be alive.
    //       Errors:
    //         - corrupted double-linked list
    //         - corrupted size vs. prev_size
    // std::cout << "Map size is: " << OpcUABackend::backendClients.size() << std::endl;
    // if(OpcUABackend::backendClients.contains(_connection->client.get())) {
    // OpcUABackend::backendClients.erase(_connection->client.get());
    // }
  };
  void OpcUABackend::browseRecursive(UA_NodeId startingNode) {
    // connection is locked in fillCatalogue
    UA_BrowseDescription* bd = UA_BrowseDescription_new();
    UA_BrowseDescription_init(bd);
    bd->nodeId = startingNode;
    bd->browseDirection = UA_BROWSEDIRECTION_FORWARD;
    bd->resultMask = UA_BROWSERESULTMASK_ALL;
    //    bd->nodeClassMask = UA_NODECLASS_VARIABLE; //search only variable nodes

    UA_BrowseRequest browseRequest;
    UA_BrowseRequest_init(&browseRequest);
    browseRequest.nodesToBrowse = bd;
    browseRequest.nodesToBrowseSize = 1;

    UA_BrowseResponse brp = UA_Client_Service_browse(_connection->client.get(), browseRequest);
    if(brp.resultsSize > 0) {
      for(size_t i = 0; i < brp.results[0].referencesSize; i++) {
        if(brp.results[0].references[i].nodeClass == UA_NODECLASS_OBJECT) {
          browseRecursive(brp.results[0].references[i].nodeId.nodeId);
        }
        if(brp.results[0].references[i].nodeClass == UA_NODECLASS_VARIABLE) {
          if(brp.results[0].references[i].nodeId.nodeId.identifierType == UA_NODEIDTYPE_STRING) {
            addCatalogueEntry(brp.results[0].references[i].nodeId.nodeId);
          }
        }
      }
    }
    bd->nodeId = UA_NODEID_NULL;
    UA_BrowseRequest_clear(&browseRequest);
    UA_BrowseResponse_clear(&brp);
  }

  void OpcUABackend::getNodesFromMapfile() {
    try {
      OPCUAMapFileReader reader(_mapfile, _rootNode);
      for(const auto& element : reader.elements) {
        if(element._name.empty()) {
          addCatalogueEntry(element._node, nullptr, element._range);
        }
        else {
          addCatalogueEntry(element._node, std::make_shared<std::string>(element._name), element._range);
        }
      }
      for(const auto& event : reader.events) {
        addCatalogueEntryEvent(event);
      }
      UA_LOG_INFO(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
          "Set up OPC UA device from map file %s using XML reader.", _mapfile.c_str());
    }
    catch(...) {
      UA_LOG_WARNING(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
          "Failed setting up OPC UA device from map file %s using XML reader. Trying legacy map file style.",
          _mapfile.c_str());

      boost::char_separator<char> sep{"\t ", "", boost::drop_empty_tokens};
      std::string line;
      std::ifstream mapfile(_mapfile);
      if(mapfile.is_open()) {
        while(std::getline(mapfile, line)) {
          if(line.empty() || line[0] == '#' || line[0] == '<') {
            continue;
          }
          tokenizer tok{line, sep};
          size_t nTokens = std::distance(tok.begin(), tok.end());
          if(nTokens != 2 && nTokens != 3) {
            UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
                "Wrong number of tokens (%s) in opcua mapfile %s line (-> line is ignored): \n %s",
                std::to_string(nTokens).c_str(), _mapfile.c_str(), line.c_str());
            continue;
          }
          auto it = tok.begin();
          std::shared_ptr<std::string> nodeName = nullptr;
          try {
            if(nTokens == 3) {
              nodeName = std::make_shared<std::string>(*it);
              it++;
            }
            UA_UInt32 id = std::stoul(*it);
            it++;
            UA_UInt16 ns = std::stoul(*it);
            addCatalogueEntry(UA_NODEID_NUMERIC(ns, id), nodeName);
          }
          catch(std::invalid_argument& e) {
            try {
              it = tok.begin();
              if(nTokens == 3) {
                nodeName = std::make_shared<std::string>(*it);
                it++;
              }
              std::string id = _rootNode + (*it);
              it++;
              UA_UInt16 ns = std::stoul(*it);
              addCatalogueEntry(UA_NODEID_STRING(ns, (char*)id.c_str()), nodeName);
            }
            catch(std::invalid_argument& innerError) {
              UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
                  "Failed reading the following line from mapping file %s:\n %s", _mapfile.c_str(), line.c_str());
            }
            catch(std::out_of_range& e) {
              UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
                  "Failed reading the following line from mapping file %s (Namespace id is out of range!):\n %s",
                  _mapfile.c_str(), line.c_str());
            }
          }
          catch(std::out_of_range& e) {
            UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
                "Failed reading the following line from mapping file %s (Namespace id or Node id is out of range!):\n "
                "%s",
                _mapfile.c_str(), line.c_str());
          }
        }
        mapfile.close();
      }
      else {
        UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "Failed reading opcua mapfile: %s",
            _mapfile.c_str());
        throw ChimeraTK::runtime_error(std::string("Failed reading opcua mapfile: ") + _mapfile);
      }
    }
    if(_catalogue_mutable.getNumberOfRegisters() == 0) {
      throw ChimeraTK::runtime_error(std::string("No elements added to the catalogue from the map file: ") + _mapfile);
    }
  }

  void OpcUABackend::fillCatalogue(const std::string& cacheFile) {
    std::lock_guard<std::mutex> lock(_connection->client_lock);
    if(_mapfile.empty()) {
      if(_rootNode.empty()) {
        UA_LOG_INFO(
            &OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "Setting up OPC-UA catalog by browsing the server.");
        browseRecursive();
      }
      else {
        UA_LOG_INFO(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
            "Setting up OPC-UA catalog by browsing the server using the root node: %s.", _rootNode.c_str());
        try {
          browseRecursive(UA_NODEID_STRING(_rootNS, (char*)_rootNode.c_str()));
        }
        catch(...) {
          throw ChimeraTK::runtime_error("root node not formatted correct. Expected ns:nodeid or ns:nodename!");
        }
      }
    }
    else {
      UA_LOG_INFO(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
          "Setting up OPC-UA catalog by reading the map file: %s", _mapfile.c_str());

      getNodesFromMapfile();
    }
    if(!cacheFile.empty()) {
      Cache::saveCatalogue(_catalogue_mutable, cacheFile);
    }
    _catalogue_filled = true;
  }

  void OpcUABackend::addCatalogueEntryEvent(const MapEvent& event) {
    _catalogue_mutable.addPropertyVoid(_connection->serverAddress, event);
  }

  void OpcUABackend::addCatalogueEntry(
      const UA_NodeId& node, const std::shared_ptr<std::string>& nodeName, const std::string& range) {
    // connection is locked in fillCatalogue
    std::string description;
    UA_UInt32 dataType;
    size_t arrayLength;
    bool isReadonly;

    std::string localNodeName;
    if(nodeName == nullptr) {
      // used when reading nodes from server
      if(node.identifierType == UA_NODEIDTYPE_STRING) {
        localNodeName = std::string((char*)node.identifier.string.data, node.identifier.string.length);
      }
      else {
        localNodeName = std::string("numeric/") + std::to_string(node.identifier.numeric);
      }
      if(localNodeName.at(0) == '/') {
        localNodeName = localNodeName.substr(1, localNodeName.size() - 1);
      }

      // remove "Dir" from node name
      auto localRootName = _rootNode;
      auto path = localRootName.rfind("Dir");
      if(path == (localRootName.length() - 3)) {
        // remove "Dir" only if it is at the end of the rootNode name
        localRootName = localRootName.substr(0, path);
      }
      localNodeName.erase(0, localRootName.length());
    }
    else {
      localNodeName = *(nodeName.get());
    }

    UA_NodeId* id = UA_NodeId_new();
    UA_StatusCode retval = UA_Client_readDataTypeAttribute(_connection->client.get(), node, id);
    if(retval != UA_STATUSCODE_GOOD) {
      UA_NodeId_delete(id);
      UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
          "Failed to read data type from variable: %s with reason: %s. Variable is not added to the catalog.",
          localNodeName.c_str(), UA_StatusCode_name(retval));
      return;
    }
    dataType = id->identifier.numeric;
    UA_NodeId_delete(id);
    if(dataType > 12 || dataType < 1) {
      UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
          "Failed to determine data type for node: %s  -> entry is not added to the catalogue.", localNodeName.c_str());
      return;
    }

    UA_LocalizedText* text = UA_LocalizedText_new();
    retval = UA_Client_readDescriptionAttribute(_connection->client.get(), node, text);
    if(retval != UA_STATUSCODE_GOOD) {
      UA_LocalizedText_delete(text);
      UA_LOG_WARNING(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
          "Failed to read data description from variable: %s with reason: %s.", localNodeName.c_str(),
          UA_StatusCode_name(retval));
    }
    else {
      description = std::string((char*)text->text.data, text->text.length);
      UA_LocalizedText_delete(text);
    }

    UA_Variant* val = UA_Variant_new();
    retval = UA_Client_readValueAttribute(_connection->client.get(), node, val);
    if(retval != UA_STATUSCODE_GOOD) {
      UA_Variant_delete(val);
      UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
          "Failed to read data from variable: %s with reason: %s. Variable is not added to the catalog.",
          localNodeName.c_str(), UA_StatusCode_name(retval));
      return;
    }
    if(UA_Variant_isScalar(val)) {
      arrayLength = 1;
    }
    else if(val->arrayLength == 0) {
      UA_Variant_delete(val);
      UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
          "Array length of variable: %s  is 0!. Variable is not added to the catalog.", localNodeName.c_str());
      return;
    }
    else {
      if(range.empty()) {
        arrayLength = val->arrayLength;
      }
      else {
        auto uaRange = UA_NUMERICRANGE(range.c_str());
        if(uaRange.dimensionsSize > 1) {
          UA_Variant_delete(val);
          UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
              "Given range dimension has to be 1. You passed %s which corresponds to dimension %ld", range.c_str(),
              uaRange.dimensionsSize);
          return;
        }
        arrayLength = (uaRange.dimensions->max - uaRange.dimensions->min) + 1;
        UA_LOG_INFO(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
            "Array length is set to %ld. You passed range string: %s", arrayLength, range.c_str());
        UA_free(uaRange.dimensions);
      }
    }
    UA_Variant_delete(val);

    UA_Byte accessLevel;
    retval = UA_Client_readAccessLevelAttribute(_connection->client.get(), node, &accessLevel);
    if(retval != UA_STATUSCODE_GOOD) {
      UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
          "Failed to read access level from variable: %s with reason: %s. Variable is not added to the catalog.",
          localNodeName.c_str(), UA_StatusCode_name(retval));
      return;
    }
    isReadonly = !(accessLevel & UA_ACCESSLEVELMASK_WRITE);
    try {
      _catalogue_mutable.addProperty(
          node, localNodeName, range, dataType, arrayLength, _connection->serverAddress, description, isReadonly);
    }
    catch(ChimeraTK::runtime_error& e) {
      UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
          "Failed to add variable: %s to the catalogue with reason: %s.", localNodeName.c_str(), e.what());
    }
  }

  void OpcUABackend::resetClient() {
    if(_subscriptionManager) {
      _subscriptionManager->deactivate();
      _subscriptionManager->resetMonitoredItems();
      _subscriptionManager->stopClientThread();
    }
    /*
     *  close connection
     *
     *  In the tests after unlocking the server the client reused the session that
     *  was active before the locking the server. In that case no initial value was sent.
     *  By closing the session we force an initial value to be send when reconnecting the
     *  client.
     */
    {
      std::lock_guard<std::mutex> lock(_connection->client_lock);
      _connection->close();
    }
  }

  void OpcUABackend::open() {
    /* Normally client is already connected in the constructor.
     * But open() is also called by ApplicationCore in case an error
     * was detected by the Backend (i.e. an exception was thrown
     * by one of the RegisterAccessors).
     */

    // if an error was seen by the accessor the error is in the queue but as long as no read happened setException is
    // not called but in the tests the device is reset without calling read in between -> so we need to check the
    // connection here
    // -> to make sure the Subscription internal thread is stopped.
    if(!_connection->isConnected()) {
      UA_LOG_DEBUG(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "Opening the device: %s",
          _connection->serverAddress.c_str());
      if(_subscriptionManager) {
        _subscriptionManager->stopClientThread();
      }
      connect();
    }

    // wait at maximum 100ms for the client to come up
    uint i = 0;
    while(!_connection->isConnected()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
      ++i;
      if(i > 4) {
        throw ChimeraTK::runtime_error("Connection could not be established.");
      }
    }
    setOpenedAndClearException();
  }

  void OpcUABackend::close() {
    _opened = false;
    UA_LOG_INFO(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "Closing the device: %s",
        _connection->serverAddress.c_str());
    resetClient();
    //\ToDo: Check if we should reset the catalogue after closing. The UnifiedBackendTest will fail in that case.
    //    _catalogue_mutable = RegisterCatalogue();
    //    _catalogue_filled = false;
  }

  void OpcUABackend::connect() {
    resetClient();
    UA_StatusCode retval;
    {
      std::lock_guard<std::mutex> lock(_connection->client_lock);
      /** Connect **/
      if(!_connection->certificate.empty() && !_connection->key.empty()) {
        retval = UA_Client_connect(_connection->client.get(), _connection->serverAddress.c_str());
      }
      else {
        if(_connection->username.empty() || _connection->password.empty()) {
          retval = UA_Client_connect(_connection->client.get(), _connection->serverAddress.c_str());
        }
        else {
          retval = UA_Client_connectUsername(_connection->client.get(), _connection->serverAddress.c_str(),
              _connection->username.c_str(), _connection->password.c_str());
        }
      }
    }
    if(retval != UA_STATUSCODE_GOOD) {
      std::stringstream ss;
      ss << "Failed to connect to opc server: " << _connection->serverAddress
         << " with reason: " << UA_StatusCode_name(retval);
      throw ChimeraTK::runtime_error(ss.str());
    }
    UA_LOG_INFO(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "Connection established:  %s ",
        _connection->serverAddress.c_str());
    // if already setup subscriptions where used
    if(_subscriptionManager) {
      _subscriptionManager->prepare();
    }
  }

  void OpcUABackend::activateAsyncRead() noexcept {
    std::lock_guard<std::mutex> lock(_asyncReadLock);
    if(!isFunctional()) {
      return;
    }
    if(!_subscriptionManager) {
      _subscriptionManager = std::make_unique<OPCUASubscriptionManager>(_connection);
    }
    _subscriptionManager->activate();

    // Check if thread is already running-> happens if a second logicalNameMappingBackend is calling activateAsyncRead
    // after a first one called activateAsyncRead already
    if(_subscriptionManager->opcuaThread == nullptr) {
      _subscriptionManager->start();
      // sleep twice the publishing interval to make sure initial values are written
      std::this_thread::sleep_for(std::chrono::milliseconds(2 * (uint32_t)_connection->publishingInterval));
    }
  }

  void OpcUABackend::activateSubscriptionSupport() {
    if(!_subscriptionManager) {
      _subscriptionManager = std::make_unique<OPCUASubscriptionManager>(_connection);
    }
  }

  void OpcUABackend::setExceptionImpl() noexcept {
    if(_subscriptionManager) {
      _subscriptionManager->deactivateAllAndPushException();
    }
  }

  template<typename UserType>
  boost::shared_ptr<NDRegisterAccessor<UserType>> OpcUABackend::getRegisterAccessor_impl(
      const RegisterPath& registerPathName, size_t numberOfWords, size_t wordOffsetInRegister, AccessModeFlags flags) {
    std::string path = _connection->serverAddress + registerPathName;

    if(_catalogue_mutable.getNumberOfRegisters() == 0) {
      throw ChimeraTK::logic_error("No registers found in the catalog.");
    }

    OpcUABackendRegisterInfo* info = nullptr;
    for(auto it = _catalogue_mutable.begin(), ite = _catalogue_mutable.end(); it != ite; it++) {
      if(it->getRegisterName() == registerPathName) {
        info = dynamic_cast<OpcUABackendRegisterInfo*>(&(*it));
        break;
      }
    }
    if(info == nullptr) {
      throw ChimeraTK::logic_error(
          std::string("Requested register (") + registerPathName + ") was not found in the catalog.");
    }

    if(numberOfWords + wordOffsetInRegister > info->arrayLength || (numberOfWords == 0 && wordOffsetInRegister > 0)) {
      std::stringstream ss;
      ss << "Requested number of words/elements ( " << numberOfWords << ") with offset " << wordOffsetInRegister
         << " exceeds the number of available words/elements: " << info->arrayLength;
      throw ChimeraTK::logic_error(ss.str());
    }

    if(numberOfWords == 0) {
      numberOfWords = info->arrayLength;
    }

    switch(info->dataType) {
      case 1:
        return boost::make_shared<OpcUABackendRegisterAccessor<UA_Boolean, UserType>>(
            path, shared_from_this(), registerPathName, info, flags, numberOfWords, wordOffsetInRegister);
        break;
      case 2:
        return boost::make_shared<OpcUABackendRegisterAccessor<UA_SByte, UserType>>(
            path, shared_from_this(), registerPathName, info, flags, numberOfWords, wordOffsetInRegister);
        break;
      case 3:
        return boost::make_shared<OpcUABackendRegisterAccessor<UA_Byte, UserType>>(
            path, shared_from_this(), registerPathName, info, flags, numberOfWords, wordOffsetInRegister);
        break;
      case 4:
        return boost::make_shared<OpcUABackendRegisterAccessor<UA_Int16, UserType>>(
            path, shared_from_this(), registerPathName, info, flags, numberOfWords, wordOffsetInRegister);
        break;
      case 5:
        return boost::make_shared<OpcUABackendRegisterAccessor<UA_UInt16, UserType>>(
            path, shared_from_this(), registerPathName, info, flags, numberOfWords, wordOffsetInRegister);
        break;
      case 6:
        return boost::make_shared<OpcUABackendRegisterAccessor<UA_Int32, UserType>>(
            path, shared_from_this(), registerPathName, info, flags, numberOfWords, wordOffsetInRegister);
        break;
      case 7:
        return boost::make_shared<OpcUABackendRegisterAccessor<UA_UInt32, UserType>>(
            path, shared_from_this(), registerPathName, info, flags, numberOfWords, wordOffsetInRegister);
        break;
      case 8:
        return boost::make_shared<OpcUABackendRegisterAccessor<UA_Int64, UserType>>(
            path, shared_from_this(), registerPathName, info, flags, numberOfWords, wordOffsetInRegister);
        break;
      case 9:
        return boost::make_shared<OpcUABackendRegisterAccessor<UA_UInt64, UserType>>(
            path, shared_from_this(), registerPathName, info, flags, numberOfWords, wordOffsetInRegister);
        break;
      case 10:
        return boost::make_shared<OpcUABackendRegisterAccessor<UA_Float, UserType>>(
            path, shared_from_this(), registerPathName, info, flags, numberOfWords, wordOffsetInRegister);
        break;
      case 11:
        return boost::make_shared<OpcUABackendRegisterAccessor<UA_Double, UserType>>(
            path, shared_from_this(), registerPathName, info, flags, numberOfWords, wordOffsetInRegister);
        break;
      case 12:
        return boost::make_shared<OpcUABackendRegisterAccessor<UA_String, UserType>>(
            path, shared_from_this(), registerPathName, info, flags, numberOfWords, wordOffsetInRegister);
        break;
      case 2041:
        return boost::make_shared<OpcUABackendRegisterAccessor<UA_UInt32, UserType>>(
            path, shared_from_this(), registerPathName, info, flags, numberOfWords, wordOffsetInRegister);
        break;
      default:
        throw ChimeraTK::runtime_error(std::string("Type ") + std::to_string(info->dataType) + " not implemented.");
        break;
    }
  }

  OpcUABackend::BackendRegisterer::BackendRegisterer() {
    BackendFactory::getInstance().registerBackendType("opcua", &OpcUABackend::createInstance,
        {"port", "username", "password", "map", "publishingInterval", "rootNode", "connectionTimeout", "certificate",
            "privateKey", "cacheFile"});
    std::cout << "BackendRegisterer: registered backend type opcua" << std::endl;
  }

  RegisterCatalogue OpcUABackend::getRegisterCatalogue() const {
    return RegisterCatalogue(_catalogue_mutable.clone());
  }

  boost::shared_ptr<DeviceBackend> OpcUABackend::createInstance(
      std::string address, std::map<std::string, std::string> parameters) {
    if(parameters["port"].empty()) {
      throw ChimeraTK::logic_error("Missing OPC-UA port.");
    }

    std::string serverAddress = std::string("opc.tcp://") + address + ":" + parameters["port"];
    double publishingInterval = 500.0;
    if(!parameters["publishingInterval"].empty()) {
      publishingInterval = std::stod(parameters["publishingInterval"]);
    }

    bool trustAny = false;
    if(!parameters["trustAny"].empty()) {
      auto testStr = parameters["trustAny"];
      testStr = boost::algorithm::to_upper_copy(testStr);
      if(testStr == "1" || testStr == "TRUE" || testStr == "YES") {
        trustAny = true;
      }
    }
    ulong rootNS;
    std::string rootName;
    if(parameters["map"].empty()) {
      if(!parameters["rootNode"].empty()) {
        // prepare automatic browsing
        auto pos = parameters["rootNode"].find_first_of(':');
        if(pos == std::string::npos) {
          throw ChimeraTK::runtime_error(
              "root node does not contain delimiter ':' formatted correct. Expected ns:nodeid or ns:nodename!");
        }
        try {
          rootNS = std::stoul(parameters["rootNode"].substr(0, pos));
        }
        catch(...) {
          throw ChimeraTK::runtime_error("failed to determine ns from root node");
        }
        rootName = parameters["rootNode"].substr(pos + 1);
        UA_LOG_INFO(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
            "Set root name for automatic browsing to: %s. Name space: %ld", rootName.c_str(), rootNS);
      }
    }
    else {
      // prepare map file based browsing
      if(!parameters["rootNode"].empty()) {
        rootName = parameters["rootNode"];
      }
    }
    uint32_t connectionTimeout = 5000;
    if(!parameters["connectionTimeout"].empty()) {
      connectionTimeout = std::stoul(parameters["connectionTimeout"]);
    }
    UA_LOG_INFO(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND, "Connection timeout is set to: %lu ms",
        connectionTimeout);

    UA_LogLevel logLevel = UA_LOGLEVEL_INFO;
    if(!parameters["logLevel"].empty()) {
      std::transform(
          parameters["logLevel"].begin(), parameters["logLevel"].end(), parameters["logLevel"].begin(), ::toupper);
      if(parameters["logLevel"] == "DEBUG") {
        logLevel = UA_LOGLEVEL_DEBUG;
      }
      else if(parameters["logLevel"] == "INFO") {
        logLevel = UA_LOGLEVEL_INFO;
      }
      else if(parameters["logLevel"] == "WARNING") {
        logLevel = UA_LOGLEVEL_WARNING;
      }
      else if(parameters["logLevel"] == "TRACE") {
        logLevel = UA_LOGLEVEL_TRACE;
      }
      else if(parameters["logLevel"] == "FATAL") {
        logLevel = UA_LOGLEVEL_FATAL;
      }
      else if(parameters["logLevel"] == "ERROR") {
        logLevel = UA_LOGLEVEL_ERROR;
      }
      else {
        UA_LOG_WARNING(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
            "Wrong log level in mapping file: %s. Allowed are: trace, debug, info, warning, error, fatal.",
            parameters["logLevel"].c_str());
      }
    }

    return boost::shared_ptr<DeviceBackend>(new OpcUABackend(serverAddress, parameters["username"],
        parameters["password"], parameters["map"], publishingInterval, rootName, rootNS, connectionTimeout, logLevel,
        parameters["certificate"], parameters["privateKey"], trustAny, parameters["trustListFolder"],
        parameters["revocationListFolder"], parameters["cacheFile"]));
  }
} // namespace ChimeraTK
