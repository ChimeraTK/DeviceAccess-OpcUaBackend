// SPDX-FileCopyrightText: Helmholtz-Zentrum Dresden-Rossendorf, FWKE, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later
/*
 * RegisterInfo.cc
 *
 *  Created on: Sep 18, 2025
 *      Author: Klaus Zenker (HZDR)
 */

#include "RegisterInfo.h"

#include <string>

namespace ChimeraTK {
  void OpcUaBackendRegisterCatalogue::addProperty(const UA_NodeId& node, const std::string& browseName,
      const std::string& range, const UA_UInt32& dataType, const size_t& arrayLength, const std::string& serverAddress,
      const std::string& description, const bool& isReadonly) {
    //    OpcUABackendRegisterInfo entry{serverAddress, browseName};
    //    UA_NodeId_copy(&node, &entry._id);
    OpcUABackendRegisterInfo entry{serverAddress, browseName, node};
    entry.dataType = dataType;
    entry.description = description;
    entry.arrayLength = arrayLength;
    entry.isReadonly = isReadonly;
    entry.accessModes.add(AccessMode::wait_for_new_data);
    entry.indexRange = range;
    entry.dataDescriptor = OpcUABackendRegisterInfo::getDataDescriptorFromDataType(entry.dataType);
    if(entry.dataDescriptor.fundamentalType() == DataDescriptor::FundamentalType::undefined) {
      throw ChimeraTK::runtime_error("Unsupported data type " + std::to_string(dataType) + " for register " +
          browseName + " in server " + serverAddress);
    }
    addRegister(entry);
  }

  void OpcUaBackendRegisterCatalogue::addPropertyVoid(const std::string& serverAddress, const MapEvent& event) {
    OpcUABackendRegisterInfo entry{serverAddress, event._targetName, event._sourceNode, event._eventFilter,
        event._eventFilterStr, event._queueSize};
    //    entry.dataType = 2041; // BaseEventType
    //    entry.dataDescriptor = DataDescriptor(DataDescriptor::FundamentalType::nodata, false, false, 0, 0,
    //    DataType::Void); entry.accessModes.add(AccessMode::wait_for_new_data); entry.arrayLength = 1;
    //    addRegister(entry);
    for(const auto& field : event._fields) {
      OpcUABackendRegisterInfo entry{serverAddress, field._targetName, event._sourceNode, event._eventFilter,
          event._eventFilterStr, event._queueSize, field};
      if(field._fieldName == "Validity") {
        entry.dataType = 2041; // BaseEventType
        entry.dataDescriptor =
            DataDescriptor(DataDescriptor::FundamentalType::nodata, false, false, 0, 0, DataType::Void);
        entry.accessModes.add(AccessMode::wait_for_new_data);
      }
      else {
        entry.dataType = field._dataType;
        entry.dataDescriptor = OpcUABackendRegisterInfo::getDataDescriptorFromDataType(entry.dataType);
        entry.isEventData = true;
      }

      entry.accessModes.add(AccessMode::wait_for_new_data);
      entry.arrayLength = 1;
      addRegister(entry);
    }
  }

  DataDescriptor OpcUABackendRegisterInfo::getDataDescriptorFromDataType(const UA_UInt32& dataType) {
    // Maximum number of decimal digits to display a float without loss in non-exponential display, including
    // sign, leading 0, decimal dot and one extra digit to avoid rounding issues (hence the +4).
    // This computation matches the one performed in the NumericAddressedBackend catalogue.
    size_t floatMaxDigits =
        std::max(std::log10(std::numeric_limits<float>::max()), -std::log10(std::numeric_limits<float>::denorm_min())) +
        4;
    DataDescriptor dataDescriptor;
    switch(dataType) {
      case 1: /*BOOL*/
        dataDescriptor = DataDescriptor(DataDescriptor::FundamentalType::boolean, true, true, 320, 300);
        break;
      case 2: /*SByte aka int8*/
        dataDescriptor = DataDescriptor(DataDescriptor::FundamentalType::numeric, true, true, 4, 300);
        break;
      case 3: /*BYTE aka uint8*/
        dataDescriptor = DataDescriptor(DataDescriptor::FundamentalType::numeric, true, false, 3, 300);
        break;
      case 4: /*Int16*/
        dataDescriptor = DataDescriptor(DataDescriptor::FundamentalType::numeric, true, true, 5, 300);
        break;
      case 5: /*UInt16*/
        dataDescriptor = DataDescriptor(DataDescriptor::FundamentalType::numeric, true, false, 6, 300);
        break;
      case 6: /*Int32*/
        dataDescriptor = DataDescriptor(DataDescriptor::FundamentalType::numeric, true, true, 10, 300);
        break;
      case 7: /*UInt32*/
        dataDescriptor = DataDescriptor(DataDescriptor::FundamentalType::numeric, true, false, 11, 300);
        break;
      case 8: /*Int64*/
        dataDescriptor = DataDescriptor(DataDescriptor::FundamentalType::numeric, true, true, 320, 300);
        break;
      case 9: /*UInt64*/
        dataDescriptor = DataDescriptor(DataDescriptor::FundamentalType::numeric, true, false, 320, 300);
        break;
      case 10: /*Float*/
        dataDescriptor = DataDescriptor(DataDescriptor::FundamentalType::numeric, false, true, floatMaxDigits, 300);
        break;
      case 11: /*Double*/
        dataDescriptor = DataDescriptor(DataDescriptor::FundamentalType::numeric, false, true, 300, 300);
        break;
      case 12: /*String*/
        dataDescriptor = DataDescriptor(DataDescriptor::FundamentalType::string, true, true, 320, 300);
        break;
      default:
        break;
    }
    return dataDescriptor;
  }
} // namespace ChimeraTK
