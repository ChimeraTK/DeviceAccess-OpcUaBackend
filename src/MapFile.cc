// SPDX-FileCopyrightText: Helmholtz-Zentrum Dresden-Rossendorf, FWKE, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later
/*
 * MapFile.cc
 *
 *  Created on: Aug 7, 2024
 *      Author: Klaus Zenker (HZDR)
 */

#include "MapFile.h"

#include "OPC-UA-Backend.h"
#include "XmlTools.h"

#include <libxml++/libxml++.h>
#include <open62541/client_highlevel.h>
#include <open62541/types.h>
#include <open62541/util.h>

#include <boost/algorithm/string.hpp>

#include <utility>

namespace ChimeraTK {
  OPCUAMapFileReader::OPCUAMapFileReader(const std::string& filePath, const std::string& rootNode)
  : _file(filePath), _serverRootNode(rootNode) {
    auto parser = createDomParser(filePath);
    _rootNode = getRootNode(parser, "opcua_map");
    readElements();
    if(elements.empty() && events.empty()) {
      UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
          "No valid entries found in opcua map file %s.", filePath.c_str());
      throw ChimeraTK::runtime_error("No elements found in the map file!");
    }
  }

  void OPCUAMapFileReader::readElements() {
    for(auto* const i : _rootNode->get_children()) {
      std::string nsString, name, range, node, filterContent;
      bool isChimeraTKEvent = false;
      const auto* reg = dynamic_cast<const xmlpp::Element*>(i);
      if(reg == nullptr) {
        continue;
      }
      if(reg->get_name() == "pv") {
        node = reg->get_child_text()->get_content();
        auto* nsAttribute = reg->get_attribute("ns");
        if(nsAttribute) {
          nsString = nsAttribute->get_value();
        }
        auto* nameAttribute = reg->get_attribute("name");
        if(nameAttribute) {
          name = nameAttribute->get_value();
        }
        auto* rangeAttribute = reg->get_attribute("range");
        if(rangeAttribute) {
          range = rangeAttribute->get_value();
        }
        try {
          UA_UInt32 id = std::stoul(node);
          UA_UInt16 ns = std::stoul(nsString);
          elements.emplace_back(id, ns, range, name);
        }
        catch(std::invalid_argument& e) {
          try {
            UA_UInt16 ns = std::stoul(nsString);
            elements.emplace_back(_serverRootNode + node, ns, range, name);
          }
          catch(std::invalid_argument& innerError) {
            UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
                "Failed reading line %d from opcua map file %s.", reg->get_line(), _file.c_str());
          }
          catch(std::out_of_range& e) {
            UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
                "Failed reading the line %d from mapping file %s (Namespace id is out of range!).", reg->get_line(),
                _file.c_str());
          }
        }
        catch(std::out_of_range& e) {
          UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
              "Failed reading line %d from mapping file %s (Namespace id or Node id is out of range!).",
              reg->get_line(), _file.c_str());
        }
      }
      if(reg->get_name() == "event") {
        auto* ctkEventAttribute = reg->get_attribute("isChimeraTKEvent");
        if(ctkEventAttribute) {
          isChimeraTKEvent = (ctkEventAttribute->get_value() == "true");
        }
        else {
          UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
              "Failed reading line %d from mapping file %s ( -> isChimeraTKEvent attribute is missing for event "
              "entry).",
              reg->get_line(), _file.c_str());
          continue;
        }
        uint queueSize = 100;
        auto* queueSizeAttribute = reg->get_attribute("queueSize");
        if(queueSizeAttribute) {
          try {
            queueSize = std::stoul(queueSizeAttribute->get_value());
          }
          catch(std::invalid_argument& e) {
            UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
                "Failed reading line %d from mapping file %s ( -> queueSize attribute is not a valid number for event "
                "entry).",
                reg->get_line(), _file.c_str());
            continue;
          }
          catch(std::out_of_range& e) {
            UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
                "Failed reading line %d from mapping file %s ( -> queueSize attribute is out of range for event "
                "entry).",
                reg->get_line(), _file.c_str());
            continue;
          }
        }
        const auto* targetNameElement = dynamic_cast<const xmlpp::Element*>(reg->get_first_child("targetName"));
        if(targetNameElement) {
          name = targetNameElement->get_child_text()->get_content();
        }
        else {
          UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
              "Failed reading line %d from mapping file %s ( -> targetName element is missing for event entry).",
              reg->get_line(), _file.c_str());
          continue;
        }
        const auto* dataElement = dynamic_cast<const xmlpp::Element*>(reg->get_first_child("data"));
        std::vector<FieldData> fields;
        if(dataElement) {
          for(auto* const fieldNode : dataElement->get_children()) {
            const auto* fieldElement = dynamic_cast<const xmlpp::Element*>(fieldNode);
            if(fieldElement == nullptr) {
              continue;
            }
            if(fieldElement->get_name() == "field") {
              std::string fieldTargetName, fieldSourceName;
              UA_UInt32 fieldDataType = 0;
              auto* targetNameAttribute = fieldElement->get_attribute("targetName");
              if(targetNameAttribute) {
                fieldTargetName = targetNameAttribute->get_value();
              }
              else {
                UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
                    "Failed reading line %d from mapping file %s ( -> targetName attribute is missing for field "
                    "entry).",
                    reg->get_line(), _file.c_str());
                continue;
              }
              auto* typeAttribute = fieldElement->get_attribute("type");
              if(typeAttribute) {
                try {
                  fieldDataType = std::stoul(typeAttribute->get_value());
                }
                catch(std::invalid_argument& e) {
                  UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
                      "Failed reading line %d from mapping file %s ( -> type attribute is not a valid number for field "
                      "entry).",
                      reg->get_line(), _file.c_str());
                  continue;
                }
                catch(std::out_of_range& e) {
                  UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
                      "Failed reading line %d from mapping file %s ( -> type attribute is out of range for field "
                      "entry).",
                      reg->get_line(), _file.c_str());
                  continue;
                }
              }
              fieldSourceName = fieldElement->get_child_text()->get_content();
              fields.emplace_back(fieldTargetName, fieldDataType, fieldSourceName);
            }
          }
        }

        const auto* filterElement = dynamic_cast<const xmlpp::Element*>(reg->get_first_child("filter"));
        std::string defaultSelect = "SELECT /Time, /EventType";
        for(const auto& field : fields) {
          defaultSelect += ", /" + field._fieldName;
        }
        if(isChimeraTKEvent) {
          defaultSelect = std::format(R"({}, /Validity WHERE /SourceName == String "{}")", defaultSelect, name);
          filterContent = defaultSelect;
        }
        // if a non CTK event with no data is subscribed the Validity data filter will fail and set the Validity to 0 in
        // the event handler. See also OPCUASubscriptionManager::eventHandler
        fields.emplace_back(name, UA_TYPES_UINT32, "Validity");
        filterContent = defaultSelect;
        if(filterElement) {
          if(isChimeraTKEvent) {
            filterContent += " AND ";
          }
          else {
            filterContent += " WHERE ";
          }
          auto tmp = filterElement->get_child_text()->get_content();
          try {
            // is_any_of avoids the std::locale lookup of the default trim(), which throws std::bad_cast if the
            // global locale has no ctype<char> facet.
            boost::algorithm::trim_if(tmp, boost::algorithm::is_any_of(" \t\r\n"));
            filterContent += tmp;
          }
          catch(std::exception& e) {
            UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
                "Failed reading line %d from mapping file %s ( -> trimming filter element failed for event entry). "
                "Error: %s "
                "\n Filter element: %s. ",
                reg->get_line(), _file.c_str(), e.what(), tmp.c_str());
            continue;
          }
          catch(...) {
            UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
                "Failed reading line %d from mapping file %s ( -> trimming filter element failed for event entry). "
                "Filter element: %s.",
                reg->get_line(), _file.c_str(), tmp.c_str());
            continue;
          }
        }
        const auto* sourceNode = dynamic_cast<const xmlpp::Element*>(reg->get_first_child("sourceNode"));
        if(sourceNode) {
          node = sourceNode->get_child_text()->get_content();
          auto* nsAttribute = sourceNode->get_attribute("ns");
          if(nsAttribute) {
            nsString = nsAttribute->get_value();
          }
          else {
            UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
                "Failed reading line %d from mapping file %s ( -> ns attribute is missing for sourceNode element).",
                reg->get_line(), _file.c_str());
            continue;
          }
        }
        else {
          UA_LOG_DEBUG(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
              "No sourceNode found in event entry at line %d from mapping file %s. Using default sourceNode i=2253.",
              reg->get_line(), _file.c_str());
          node = "2253";
          nsString = "0";
        }
        try {
          UA_UInt32 id = std::stoul(node);
          UA_UInt16 ns = std::stoul(nsString);
          events.emplace_back(id, ns, name, isChimeraTKEvent, queueSize, filterContent, fields);
        }
        catch(std::invalid_argument& e) {
          try {
            UA_UInt16 ns = std::stoul(nsString);
            events.emplace_back(_serverRootNode + node, ns, name, isChimeraTKEvent, queueSize, filterContent, fields);
          }
          catch(std::invalid_argument& innerError) {
            UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
                "Failed reading line %d from opcua map file %s. Error: %s", reg->get_line(), _file.c_str(),
                innerError.what());
          }
          catch(std::out_of_range& e) {
            UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
                "Failed reading the line %d from mapping file %s (Namespace id is out of range!).", reg->get_line(),
                _file.c_str());
          }
        }
        catch(std::out_of_range& e) {
          UA_LOG_ERROR(&OpcUABackend::backendLogger, UA_LOGCATEGORY_USERLAND,
              "Failed reading line %d from mapping file %s (Namespace id or Node id is out of range!).",
              reg->get_line(), _file.c_str());
        }
      }
    }
  }

  MapPV::MapPV(const UA_UInt32& id, const UA_UInt16& ns, const std::string& range, const std::string& name)
  : _iNode(id), _namespace(ns), _node(UA_NODEID_NUMERIC(ns, id)), _range(range), _name(name) {}
  MapPV::MapPV(const std::string& id, const UA_UInt16& ns, const std::string& range, const std::string& name)
  : _strNode(id), _namespace(ns), _range(range), _name(name) {
    _node = UA_NODEID_STRING_ALLOC(ns, _strNode.c_str());
  }

  MapPV::~MapPV() {
    UA_NodeId_clear(&_node);
  }

  MapPV::MapPV(const MapPV& other)
  : _namespace(other._namespace), _strNode(other._strNode), _iNode(other._iNode), _range(other._range),
    _name(other._name) {
    UA_NodeId_copy(&other._node, &_node);
  }

  MapPV& MapPV::operator=(const MapPV& other) {
    if(this != &other) {
      UA_NodeId_clear(&_node);
      _namespace = other._namespace;
      _strNode = other._strNode;
      _iNode = other._iNode;
      _range = other._range;
      _name = other._name;
      UA_NodeId_copy(&other._node, &_node);
    }
    return *this;
  }

  MapPV::MapPV(MapPV&& other) noexcept
  : _namespace(other._namespace), _strNode(std::move(other._strNode)), _iNode(other._iNode), _node(other._node),
    _range(std::move(other._range)), _name(std::move(other._name)) {
    UA_NodeId_init(&other._node); // Reset source so it won't free our data
  }

  MapPV& MapPV::operator=(MapPV&& other) noexcept {
    if(this != &other) {
      UA_NodeId_clear(&_node);
      _namespace = other._namespace;
      _strNode = std::move(other._strNode);
      _iNode = other._iNode;
      _node = other._node;
      _range = std::move(other._range);
      _name = std::move(other._name);
      UA_NodeId_init(&other._node); // Reset source
    }
    return *this;
  }

  MapEvent::MapEvent(const UA_UInt32& sourceID, const UA_UInt16& ns, const std::string& targetName,
      const bool& isChimeraTKEvent, const uint32_t& queueSize, const std::string& eventFilterStr,
      const std::vector<FieldData>& fields)
  : _sourceNodeInt(sourceID), _sourceNode(UA_NODEID_NUMERIC(ns, sourceID)), _namespace(ns), _targetName(targetName),
    _fields(fields), isChimeraTKEvent(isChimeraTKEvent), _queueSize(queueSize), _eventFilterStr(eventFilterStr) {
    UA_EventFilter_init(&_eventFilter);
    UA_StatusCode rc =
        UA_EventFilter_parse(&_eventFilter, UA_STRING(const_cast<char*>(eventFilterStr.c_str())), nullptr);
    if(rc != UA_STATUSCODE_GOOD) {
      throw std::invalid_argument(std::string("Parse filter query failed: ") + UA_StatusCode_name(rc));
    }
  };

  MapEvent::MapEvent(const std::string& sourceID, const UA_UInt16& ns, const std::string& targetName,
      const bool& isChimeraTKEvent, const uint32_t& queueSize, const std::string& eventFilterStr,
      const std::vector<FieldData>& fields)
  : _sourceNodeStr(sourceID), _namespace(ns), _targetName(targetName), _fields(fields),
    isChimeraTKEvent(isChimeraTKEvent), _queueSize(queueSize), _eventFilterStr(eventFilterStr) {
    UA_EventFilter_init(&_eventFilter);
    _sourceNode = UA_NODEID_STRING_ALLOC(ns, sourceID.c_str());
    UA_StatusCode rc =
        UA_EventFilter_parse(&_eventFilter, UA_STRING(const_cast<char*>(eventFilterStr.c_str())), nullptr);
    if(rc != UA_STATUSCODE_GOOD) {
      throw std::invalid_argument(std::string("Parse filter query failed: ") + UA_StatusCode_name(rc));
    }
  };

  MapEvent::~MapEvent() {
    UA_NodeId_clear(&_sourceNode);
    UA_EventFilter_clear(&_eventFilter);
  }

  MapEvent::MapEvent(const MapEvent& other)
  : _namespace(other._namespace), _sourceNodeStr(other._sourceNodeStr), _sourceNodeInt(other._sourceNodeInt),
    _fields(other._fields), _targetName(other._targetName), isChimeraTKEvent(other.isChimeraTKEvent),
    _eventFilterStr(other._eventFilterStr), _queueSize(other._queueSize) {
    UA_NodeId_copy(&other._sourceNode, &_sourceNode);
    UA_EventFilter_copy(&other._eventFilter, &_eventFilter);
  }
  MapEvent& MapEvent::operator=(const MapEvent& other) {
    if(this != &other) {
      UA_NodeId_clear(&_sourceNode);
      UA_EventFilter_clear(&_eventFilter);
      _namespace = other._namespace;
      _sourceNodeStr = other._sourceNodeStr;
      _sourceNodeInt = other._sourceNodeInt;
      _fields = other._fields;
      _targetName = other._targetName;
      isChimeraTKEvent = other.isChimeraTKEvent;
      _queueSize = other._queueSize;
      _eventFilterStr = other._eventFilterStr;
      UA_NodeId_copy(&other._sourceNode, &_sourceNode);
      UA_EventFilter_copy(&other._eventFilter, &_eventFilter);
    }
    return *this;
  }
  MapEvent::MapEvent(MapEvent&& other) noexcept
  : _namespace(other._namespace), _sourceNodeStr(std::move(other._sourceNodeStr)), _sourceNodeInt(other._sourceNodeInt),
    _sourceNode(other._sourceNode), _fields(std::move(other._fields)), isChimeraTKEvent(other.isChimeraTKEvent),
    _queueSize(other._queueSize), _eventFilterStr(std::move(other._eventFilterStr)) {
    UA_NodeId_init(&other._sourceNode);       // Reset source so it won't free our data
    UA_EventFilter_init(&other._eventFilter); // Reset source so it won't free our data
  }
  MapEvent& MapEvent::operator=(MapEvent&& other) noexcept {
    if(this != &other) {
      UA_NodeId_clear(&_sourceNode);
      UA_EventFilter_clear(&_eventFilter);
      _namespace = other._namespace;
      _sourceNodeStr = std::move(other._sourceNodeStr);
      _sourceNodeInt = other._sourceNodeInt;
      _sourceNode = other._sourceNode;
      _fields = std::move(other._fields);
      _targetName = std::move(other._targetName);
      isChimeraTKEvent = other.isChimeraTKEvent;
      _queueSize = other._queueSize;
      _eventFilterStr = std::move(other._eventFilterStr);
      UA_NodeId_init(&other._sourceNode);       // Reset source so it won't free our data
      UA_EventFilter_init(&other._eventFilter); // Reset source so it won't
    }
    return *this;
  }

} // namespace ChimeraTK
