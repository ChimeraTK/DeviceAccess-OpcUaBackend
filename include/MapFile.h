// SPDX-FileCopyrightText: Helmholtz-Zentrum Dresden-Rossendorf, FWKE, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later
#pragma once

/*
 * MapFile.h
 *
 *  Created on: Aug 7, 2024
 *      Author: Klaus Zenker (HZDR)
 */

#include <libxml++/libxml++.h>
#include <open62541/types.h>

#include <deque>
#include <string>

namespace ChimeraTK {
  struct MapPV {
    UA_UInt16 _namespace;     ///< Namespace
    std::string _strNode{""}; ///< String node ID
    UA_UInt32 _iNode{0};
    UA_NodeId _node{};      ///< OPC UA Node Id (zero-initialized)
    std::string _range{""}; ///< Range string, e.g. 2:4
    std::string _name{""};  ///< Name that is used in the device. If empty it is constructed from the nodeID
    /**
     * Construct MapElement for int node ID.
     * @param id Node ID.
     * @param ns Namespace.
     * @param range Range string, e.g. 3:8.
     * @param name Name that is used in the device. If empty it is constructed from the nodeID
     */
    MapPV(const UA_UInt32& id, const UA_UInt16& ns, const std::string& range, const std::string& name);
    /**
     * Construct MapElement for string node ID.
     * @param id Node ID.
     * @param ns Namespace.
     * @param range Range string, e.g. 3:8.
     * @param name Name that is used in the device. If empty it is constructed from the nodeID
     */
    MapPV(const std::string& id, const UA_UInt16& ns, const std::string& range, const std::string& name);
    ~MapPV();

    // Copy constructor - deep copy the NodeId
    MapPV(const MapPV& other);
    // Copy assignment
    MapPV& operator=(const MapPV& other);
    // Move constructor - transfer ownership
    MapPV(MapPV&& other) noexcept;
    // Move assignment
    MapPV& operator=(MapPV&& other) noexcept;
  };
  struct FieldData {
    std::string _targetName{""}; ///< Name that is used in the device.
    UA_UInt32 _dataType{0};      ///< Data type of the field
    std::string _fieldName{""};  ///< Name of the field in the event
    void* _value{nullptr}; ///< Pointer to the value of the field. This is a pointer to a value of the correct type.
  };
  struct MapEvent {
    //@ToDo: Fields are not used because they are fixed in the backend to the fields needed.
    std::vector<FieldData> _fields;
    UA_UInt16 _namespace;            ///< Namespace
    std::string _sourceNodeStr{""};  ///< Source node ID as string (if applicable)
    UA_UInt32 _sourceNodeInt{0};     ///< Source node ID as integer (if applicable)
    UA_NodeId _sourceNode{};         ///< The node emitting the event
    std::string _targetName{""};     ///< The name that is used in the device.
    bool isChimeraTKEvent{false};    ///< True if the event is a ChimeraTK event, false otherwise
    UA_EventFilter _eventFilter{};   ///< The event filter for the event
    std::string _eventFilterStr{""}; ///< The event filter for the event as string
    uint32_t _queueSize{0};          ///< The queue size for the event subscription.

    /**
     * Construct MapElement for int node ID.
     * @param id Node ID of the node emitting the event.
     * @param ns Namespace of the node emitting the event.
     * @param targetName Name that is used in the device.
     * @param queueSize The queue size for the event subscription.
     * @param eventFilterStr The event filter for the event, e.g. "/SourceName == String
     * "/testVoid/output" AND /Severity >= UInt16 90". This is a string representation of the filter expression.
     * @param fields List of fields to be read when the event is triggered.
     * @param isChimeraTKEvent True if the event is a ChimeraTK event, false otherwise.
     * \throws std::invalid_argument if the event filter cannot be parsed.
     */
    MapEvent(const UA_UInt32& sourceID, const UA_UInt16& ns, const std::string& targetName,
        const bool& isChimeraTKEvent, const uint32_t& queueSize, const std::string& eventFilterStr,
        const std::vector<FieldData>& fields = {});

    /**
     * Construct MapElement for string node ID.
     * @param id Node ID of the node emitting the event.
     * @param ns Namespace of the node emitting the event.
     * @param targetName Name that is used in the device.
     * @param queueSize The queue size for the event subscription.
     * @param eventFilterStr The event filter for the event, e.g. "/SourceName == String
     * "/testVoid/output" AND /Severity >= UInt16 90". This is a string representation of the filter expression.
     * @param fields List of fields to be read when the event is triggered.
     * @param isChimeraTKEvent True if the event is a ChimeraTK event, false otherwise.
     * \throws std::invalid_argument if the event filter cannot be parsed.

     */
    MapEvent(const std::string& sourceID, const UA_UInt16& ns, const std::string& targetName,
        const bool& isChimeraTKEvent, const uint32_t& queueSize, const std::string& eventFilter,
        const std::vector<FieldData>& fields = {});
    ~MapEvent();

    // Copy constructor - deep copy the NodeId
    MapEvent(const MapEvent& other);
    // Copy assignment
    MapEvent& operator=(const MapEvent& other);
    // Move constructor - transfer ownership
    MapEvent(MapEvent&& other) noexcept;
    // Move assignment
    MapEvent& operator=(MapEvent&& other) noexcept;
  };

  struct OPCUAMapFileReader {
    /** @brief The constructor of the class creates a doc pointer depending on the file path
     *
     * @param filePath Path to a xml file which you want to read
     * @param rootNode Root node name to be prepended to all nodes. Might left empty.
     */
    explicit OPCUAMapFileReader(const std::string& filePath, const std::string& rootNode = "");
    std::deque<MapPV> elements;  ///< Contains all elements listed in the map file.
    std::deque<MapEvent> events; ///< Contains all events listed in the map file.
   private:
    /** @brief Parse the map file and fill the element list.
     */
    void readElements();
    xmlpp::Element* _rootNode{nullptr};
    std::string _file; ///< Name of the map file
    std::string _serverRootNode;
  };
} // namespace ChimeraTK
