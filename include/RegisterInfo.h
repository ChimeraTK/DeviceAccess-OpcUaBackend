// SPDX-FileCopyrightText: Helmholtz-Zentrum Dresden-Rossendorf, FWKE, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later
#pragma once

#include "MapFile.h"

#include <ChimeraTK/BackendRegisterCatalogue.h>
#include <ChimeraTK/DataDescriptor.h>

#include <open62541/client_highlevel.h>
/*
 * RegisterInfo.h
 *
 *  Created on: Sep 18, 2025
 *      Author: Klaus Zenker (HZDR)
 */
namespace ChimeraTK {
  class OpcUABackendRegisterInfo;
  class OpcUaBackendRegisterCatalogue : public ChimeraTK::BackendRegisterCatalogue<OpcUABackendRegisterInfo> {
   public:
    // Add all registers for the given property. Registers which exist already in the catalogue (with the same name) are
    // skipped.
    // \throws ChimeraTK::runtime_error if the data type is not supported.
    void addProperty(const UA_NodeId& node, const std::string& browseName, const std::string& range,
        const UA_UInt32& dataType, const size_t& arrayLength, const std::string& serverAddress,
        const std::string& description, const bool& isReadonly);
    void addPropertyVoid(const std::string& serverAddress, const MapEvent& event);
  };

  /**
   *  RegisterInfo-derived class to be put into the RegisterCatalogue
   */
  class OpcUABackendRegisterInfo : public BackendRegisterInfoBase {
    //\ToDo: Adopt for OPC UA
   public:
    OpcUABackendRegisterInfo(
        const std::string& serverAddress, const std::string& node_browseName, const UA_NodeId& idPassed)
    : serverAddress(serverAddress), nodeBrowseName(node_browseName) {
      path = RegisterPath(serverAddress) / RegisterPath(node_browseName);
      UA_NodeId_init(&id);
      UA_NodeId_copy(&idPassed, &id);
      namespaceIndex = id.namespaceIndex;
      isNumeric = id.identifierType == UA_NodeIdType::UA_NODEIDTYPE_NUMERIC;
    }

    // Constructor for event registers
    OpcUABackendRegisterInfo(const std::string& serverAddress, const std::string& node_browseName,
        const UA_NodeId& idPassed, const UA_EventFilter& filterPassed, const std::string& eventFilterStr,
        const uint32_t& queueSize = 1, const FieldData& eventFieldData = FieldData{})
    : serverAddress(serverAddress), nodeBrowseName(node_browseName), queueSize(queueSize),
      eventFilterStr(eventFilterStr), isEvent(true), eventFieldData(eventFieldData) {
      path = RegisterPath(serverAddress) / RegisterPath(node_browseName);
      UA_NodeId_init(&id);
      UA_NodeId_copy(&idPassed, &id);
      namespaceIndex = id.namespaceIndex;
      isNumeric = id.identifierType == UA_NodeIdType::UA_NODEIDTYPE_NUMERIC;
      UA_EventFilter_init(&eventFilter);
      UA_EventFilter_copy(&filterPassed, &eventFilter);
    }

    OpcUABackendRegisterInfo(const std::string& serverAddress, const std::string& node_browseName)
    : serverAddress(serverAddress), nodeBrowseName(node_browseName) {
      path = RegisterPath(serverAddress) / RegisterPath(node_browseName);
      UA_NodeId_init(&id);
      if(dataDescriptor.fundamentalType() == DataDescriptor::FundamentalType::nodata) {
        UA_EventFilter_init(&eventFilter);
      }
    }

    OpcUABackendRegisterInfo() = default;

    ~OpcUABackendRegisterInfo() override {
      if(dataDescriptor.fundamentalType() == DataDescriptor::FundamentalType::nodata) {
        UA_EventFilter_clear(&eventFilter);
      }
      UA_NodeId_clear(&id);
    }

    OpcUABackendRegisterInfo(const OpcUABackendRegisterInfo& other)
    : path(other.path), serverAddress(other.serverAddress), nodeBrowseName(other.nodeBrowseName),
      description(other.description), unit(other.unit), dataType(other.dataType), dataDescriptor(other.dataDescriptor),
      isReadonly(other.isReadonly), isNumeric(other.isNumeric), arrayLength(other.arrayLength),
      accessModes(other.accessModes), indexRange(other.indexRange), namespaceIndex(other.namespaceIndex),
      queueSize(other.queueSize), eventFilterStr(other.eventFilterStr), isEvent(other.isEvent),
      eventFieldData(other.eventFieldData), isEventData(other.isEventData) {
      UA_NodeId_init(&id);
      UA_NodeId_copy(&other.id, &id);
      if(other.isEvent) {
        UA_EventFilter_init(&eventFilter);
        UA_EventFilter_copy(&other.eventFilter, &eventFilter);
      }
    }

    OpcUABackendRegisterInfo& operator=(const OpcUABackendRegisterInfo& other) {
      path = other.path;
      serverAddress = other.serverAddress;
      nodeBrowseName = other.nodeBrowseName;
      description = other.description;
      unit = other.unit;
      dataType = other.dataType;
      dataDescriptor = other.dataDescriptor;
      isReadonly = other.isReadonly;
      isNumeric = other.isNumeric; //?< Needed for caching
      arrayLength = other.arrayLength;
      accessModes = other.accessModes;
      indexRange = other.indexRange;
      namespaceIndex = other.namespaceIndex; //?< Needed for caching
      UA_NodeId_copy(&other.id, &id);
      queueSize = other.queueSize;
      if(other.isEvent) {
        UA_EventFilter_copy(&other.eventFilter, &eventFilter);
      }
      eventFilterStr = other.eventFilterStr;
      isEvent = other.isEvent;
      isEventData = other.isEventData;
      eventFieldData = other.eventFieldData;
      return *this;
    }

    RegisterPath getRegisterName() const override { return RegisterPath(nodeBrowseName); }

    std::string getRegisterPath() const { return path; }

    unsigned int getNumberOfElements() const override { return arrayLength; }

    unsigned int getNumberOfChannels() const override { return 1; }

    const DataDescriptor& getDataDescriptor() const override { return dataDescriptor; }

    bool isReadable() const override { return true; }

    bool isWriteable() const override { return !isReadonly; }

    AccessModeFlags getSupportedAccessModes() const override { return accessModes; }

    std::unique_ptr<BackendRegisterInfoBase> clone() const override {
      return std::unique_ptr<BackendRegisterInfoBase>(new OpcUABackendRegisterInfo(*this));
    }

    static DataDescriptor getDataDescriptorFromDataType(const UA_UInt32& dataType);

    RegisterPath path;
    std::string serverAddress;
    std::string nodeBrowseName;
    std::string description;
    std::string unit;
    UA_UInt32 dataType{0};
    DataDescriptor dataDescriptor;
    bool isReadonly{true};
    bool isNumeric{true};
    uint16_t namespaceIndex{0};
    size_t arrayLength{0};
    AccessModeFlags accessModes{};
    UA_NodeId id{};
    std::string indexRange;

    // event information
    UA_EventFilter eventFilter{};
    std::string eventFilterStr;
    uint32_t queueSize{0};
    bool isEvent{false};
    bool isEventData{false};    ///< True if this is a register for event data
    FieldData eventFieldData{}; ///< Data of the event if this is an event data register
  };
} // namespace ChimeraTK
