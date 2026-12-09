// SPDX-FileCopyrightText: Helmholtz-Zentrum Dresden-Rossendorf, FWKE, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later
/*
 * CatalogueCache.cc
 *
 *  Created on: Sep 18, 2025
 *      Author: Klaus Zenker (HZDR)
 */

#include "CatalogueCache.h"

#include "MapFile.h"
#include "RegisterInfo.h"
#include "XmlTools.h"

#include <libxml++/libxml++.h>

#include <boost/algorithm/string.hpp>
#include <boost/filesystem.hpp>

#include <fstream>

namespace ChimeraTK::Cache {
  static void parseRegister(
      xmlpp::Element const* registerNode, OpcUaBackendRegisterCatalogue& catalogue, const std::string& serverAddress);
  static void addRegInfoXmlNode(const OpcUABackendRegisterInfo& r, xmlpp::Node* rootNode);

  OpcUaBackendRegisterCatalogue readCatalogue(const std::string& xmlfile) {
    OpcUaBackendRegisterCatalogue catalogue;
    auto parser = createDomParser(xmlfile);
    auto* registerList = getRootNode(parser, "catalogue");

    std::string serverAddress;
    for(auto* const node : registerList->get_children()) {
      const auto* reg = dynamic_cast<const xmlpp::Element*>(node);
      if(reg == nullptr) {
        continue;
      }
      if(reg->get_name() == "general") {
        for(auto& subnode : node->get_children()) {
          const auto* e = dynamic_cast<const xmlpp::Element*>(subnode);
          if(e == nullptr) {
            continue;
          }
          std::string nodeName = e->get_name();

          if(nodeName == "serverAddress") {
            serverAddress = e->get_child_text()->get_content();
          }
        }
      }
    }
    for(auto* const node : registerList->get_children()) {
      const auto* reg = dynamic_cast<const xmlpp::Element*>(node);
      if(reg == nullptr) {
        continue;
      }
      if(reg->get_name() != "general") {
        parseRegister(reg, catalogue, serverAddress);
      }
    }
    return catalogue;
  }

  bool isEmpty(std::ifstream& f) {
    return f.peek() == std::ifstream::traits_type::eof();
  }

  bool isEmpty(std::ifstream&& f) {
    return isEmpty(f);
  }

  /********************************************************************************************************************/

  void saveCatalogue(const OpcUaBackendRegisterCatalogue& c, const std::string& xmlfile) {
    xmlpp::Document doc;

    auto* rootNode = doc.create_root_node("catalogue", "https://github.com/ChimeraTK/DeviceAccess-OpcUaBackend", "ctk");
    rootNode->set_attribute("version", "1.0");

    auto* commonTag = rootNode->add_child("general");

    auto* serverAddressTag = commonTag->add_child("serverAddress");

    bool addressSet = false;
    for(const auto& regInfo : c) {
      if(!addressSet) {
        serverAddressTag->set_child_text(static_cast<std::string>(regInfo.serverAddress));
        addressSet = true;
      }
      addRegInfoXmlNode(regInfo, rootNode);
    }

    const std::string pathTemplate = "%%%%%%-opcua-backend-cache-%%%%%%.tmp";
    boost::filesystem::path temporaryName;

    try {
      temporaryName = boost::filesystem::unique_path(boost::filesystem::path(pathTemplate));
    }
    catch(boost::filesystem::filesystem_error& e) {
      throw ChimeraTK::runtime_error(std::string{"Failed to generate temporary path: "} + e.what());
    }

    {
      auto stream = std::ofstream(temporaryName);
      doc.write_to_stream_formatted(stream);
    }

    // check for empty tmp file:
    // xmlpp::Document::write_to_file_formatted sometimes misbehaves on exceptions, creating
    // empty files.
    if(isEmpty(std::ifstream(temporaryName))) {
      throw ChimeraTK::runtime_error(std::string{"Failed to save cache File"});
    }

    try {
      boost::filesystem::rename(temporaryName, xmlfile);
    }
    catch(boost::filesystem::filesystem_error& e) {
      throw ChimeraTK::runtime_error(std::string{"Failed to replace cache file: "} + e.what());
    }
  }

  /********************************************************************************************************************/

  void parseRegister(
      xmlpp::Element const* registerNode, OpcUaBackendRegisterCatalogue& catalogue, const std::string& serverAddress) {
    std::string nodeId, name, description, indexRange, eventFilterStr;
    std::string fieldTargetName, fieldName;
    uint32_t fieldDataType{0};
    bool isReadonly, isNumeric, isEvent;
    uint32_t typeId;
    uint16_t namespaceId;
    uint32_t queueSize;
    unsigned int length{};
    ChimeraTK::DataDescriptor descriptor{};
    ChimeraTK::AccessModeFlags flags{};

    for(const auto& node : registerNode->get_children()) {
      const auto* e = dynamic_cast<const xmlpp::Element*>(node);
      if(e == nullptr) {
        continue;
      }
      std::string nodeName = e->get_name();

      if(nodeName == "name") {
        name = e->get_child_text()->get_content();
      }
      else if(nodeName == "nodeId") {
        nodeId = e->get_child_text()->get_content();
      }
      else if(nodeName == "length") {
        length = parseLength(e);
      }
      else if(nodeName == "access_mode") {
        flags = parseAccessMode(e);
      }
      else if(nodeName == "description") {
        if(e->has_child_text()) {
          description = e->get_child_text()->get_content();
        }
      }
      else if(nodeName == "readOnly") {
        isReadonly = (bool)parseTypeId(e);
      }
      else if(nodeName == "typeId") {
        typeId = parseTypeId(e);
      }
      else if(nodeName == "nameSpace") {
        namespaceId = parseTypeId(e);
      }
      else if(nodeName == "isNumeric") {
        isNumeric = (bool)parseTypeId(e);
      }
      else if(nodeName == "indexRange") {
        if(e->has_child_text()) {
          indexRange = e->get_child_text()->get_content();
        }
      }
      else if(nodeName == "isEvent") {
        isEvent = (bool)parseTypeId(e);
      }
      else if(nodeName == "queueSize") {
        queueSize = parseTypeId(e);
      }
      else if(nodeName == "eventFilter") {
        if(e->has_child_text()) {
          eventFilterStr = e->get_child_text()->get_content();
        }
      }
      else if(nodeName == "DataField") {
        // DataField element contains targetName, dataName, and fieldName child elements
        // Handle case where DataField tag might be empty
        for(auto* const dataFieldNode : e->get_children()) {
          const auto* dataFieldElem = dynamic_cast<const xmlpp::Element*>(dataFieldNode);
          if(dataFieldElem == nullptr) {
            continue;
          }
          std::string dataFieldName = dataFieldElem->get_name();

          if(dataFieldName == "targetName") {
            if(dataFieldElem->has_child_text()) {
              fieldTargetName = dataFieldElem->get_child_text()->get_content();
            }
          }
          else if(dataFieldName == "dataName") {
            if(dataFieldElem->has_child_text()) {
              fieldDataType = std::stoul(dataFieldElem->get_child_text()->get_content());
            }
          }
          else if(dataFieldName == "fieldName") {
            if(dataFieldElem->has_child_text()) {
              fieldName = dataFieldElem->get_child_text()->get_content();
            }
          }
        }
      }
    }
    if(isEvent) {
      UA_EventFilter filter;
      UA_EventFilter_init(&filter);
      UA_StatusCode rc = UA_EventFilter_parse(&filter, UA_STRING(const_cast<char*>(eventFilterStr.c_str())), nullptr);
      if(rc != UA_STATUSCODE_GOOD) {
        throw std::invalid_argument(std::string("Parse filter query failed: ") + UA_StatusCode_name(rc));
      }
      MapEvent event{nodeId, namespaceId, name, true, queueSize, eventFilterStr};
      event._eventFilter = filter;
      event._targetName = name;

      // Add parsed FieldData if available
      if(!fieldName.empty() && fieldDataType != 0 && !fieldTargetName.empty()) {
        FieldData fieldData;
        fieldData._targetName = fieldTargetName;
        fieldData._dataType = fieldDataType;
        fieldData._fieldName = fieldName;
        event._fields.push_back(fieldData);
      }

      if(isNumeric) {
        event._sourceNode = UA_NODEID_NUMERIC(namespaceId, std::stoul(nodeId));
        catalogue.addPropertyVoid(serverAddress, event);
      }
      else {
        event._sourceNode = UA_NODEID_STRING(namespaceId, const_cast<char*>(nodeId.c_str()));
        catalogue.addPropertyVoid(serverAddress, event);
      }
    }
    else {
      if(isNumeric) {
        catalogue.addProperty(UA_NODEID_NUMERIC(namespaceId, std::stoul(nodeId)), name, indexRange, typeId, length,
            serverAddress, description, isReadonly);
      }
      else {
        catalogue.addProperty(UA_NODEID_STRING(namespaceId, const_cast<char*>(nodeId.c_str())), name, indexRange,
            typeId, length, serverAddress, description, isReadonly);
      }
    }
  }

  /********************************************************************************************************************/

  void addRegInfoXmlNode(const OpcUABackendRegisterInfo& r, xmlpp::Node* rootNode) {
    auto* registerTag = rootNode->add_child("register");

    auto* nodeIdTag = registerTag->add_child("nodeId");
    std::string name;
    if(r.isNumeric) {
      name = std::to_string(r.id.identifier.numeric);
    }
    else {
      name = std::string((char*)r.id.identifier.string.data, r.id.identifier.string.length);
    }
    nodeIdTag->set_child_text(name);

    auto* nameTag = registerTag->add_child("name");
    nameTag->set_child_text((std::string)r.getRegisterName());

    auto* descriptionTag = registerTag->add_child("description");
    descriptionTag->set_child_text(static_cast<std::string>(r.description));

    auto* lengthTag = registerTag->add_child("length");
    lengthTag->set_child_text(std::to_string(r.getNumberOfElements()));

    auto* accessMode = registerTag->add_child("access_mode");
    accessMode->set_child_text(r.accessModes.serialize());

    auto* readOnlyTag = registerTag->add_child("readOnly");
    readOnlyTag->set_child_text(std::to_string(r.isReadonly));

    auto* typeTag = registerTag->add_child("typeId");
    typeTag->set_child_text(std::to_string(r.dataType));

    auto* nsTag = registerTag->add_child("nameSpace");
    nsTag->set_child_text(std::to_string(r.namespaceIndex));

    auto* nodeTypeTag = registerTag->add_child("isNumeric");
    nodeTypeTag->set_child_text(std::to_string(r.isNumeric));

    auto* indexRangeTag = registerTag->add_child("indexRange");
    indexRangeTag->set_child_text(static_cast<std::string>(r.indexRange));

    auto* isEventTag = registerTag->add_child("isEvent");
    isEventTag->set_child_text(
        std::to_string(r.dataDescriptor.fundamentalType() == ChimeraTK::DataDescriptor::FundamentalType::nodata));
    auto* queueSizeTag = registerTag->add_child("queueSize");
    queueSizeTag->set_child_text(std::to_string(r.queueSize));
    auto* eventFilterTag = registerTag->add_child("eventFilter");
    eventFilterTag->set_child_text(r.eventFilterStr);

    auto* dataFieldTag = registerTag->add_child("DataField");

    auto* targetNameTag = dataFieldTag->add_child("targetName");
    targetNameTag->set_child_text(r.eventFieldData._targetName);

    auto* dataNameTag = dataFieldTag->add_child("dataName");
    dataNameTag->set_child_text(std::to_string(r.eventFieldData._dataType));

    auto* fieldNameTag = dataFieldTag->add_child("fieldName");
    fieldNameTag->set_child_text(r.eventFieldData._fieldName);
  }
} // namespace ChimeraTK::Cache
