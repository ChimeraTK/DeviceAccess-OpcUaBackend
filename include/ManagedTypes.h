// SPDX-FileCopyrightText: Helmholtz-Zentrum Dresden-Rossendorf, FWKE, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later
#pragma once

#include <open62541/types.h>

#include <string>
/*
 * ManagedTypes.h
 *
 *  Created on: Jan 28, 2026
 *      Author: Klaus Zenker (HZDR)
 */
namespace ChimeraTK {
  struct ManagedVariant {
    ManagedVariant();
    ~ManagedVariant();

    UA_Variant* var;
  };

  /**
   * Wrapper class for the UA_DataValue.
   *
   * It was introduced in order to clear memory from the FutureQueue that
   * is used by the OpcUABackendRegisterAccessor.
   * By default the UA_DataValue will not be cleared on destruction.
   * In the backend a ManagedDataValue is always created from a UA_DataValue
   * and after moved to the FutureQueue. Moving will not enable
   * clearing the UA_DataValue on destruction of the moved object.
   * So after the last move use clearDataOnDestruction().
   * If the assignment operator is used clearing the UA_DataValue on destruction is
   * enabled.
   */
  class ManagedDataValue {
   public:
    ManagedDataValue();

    /**
     * Does not take ownership of the internal UA_DataVale - will not be cleared.
     * This method is used to create a temporary object before moving it to the accessors
     * FutureQueue, when a second accessor is added for a Node that has already an accessor.
     *
     */
    ManagedDataValue(const ManagedDataValue& other);

    /**
     * Takes ownership by making sure the internal UA_DataVale will be cleared.
     */
    ManagedDataValue(const ManagedDataValue&& other) noexcept;

    /**
     * Does not take ownership of the internal UA_DataVale - will not be cleared.
     *
     * This method is used to create a temporary object before moving it to the accessors
     * FutureQueue
     */
    explicit ManagedDataValue(const UA_DataValue* data);

    /**
     * Does not take ownership of the internal UA_DataVale - will not be cleared.
     *
     * This method is used to create a temporary object before moving it to the accessors
     * FutureQueue
     */
    explicit ManagedDataValue(const UA_Variant* data, UA_DateTime sourceTime = UA_DateTime_now());

    /**
     * Does not take ownership of the internal UA_DataVale - will not be cleared.
     *
     * This method is used to create initial values for events.
     * If a data event is initialized a zero-initialized value of the correct type is created.
     * If a non-data event is initialized a default value with validity set to 1 is created.
     * The server timestamps isset to the current time and the source timestamp is set to 0.
     * This allows to identify initial values for event data (where the initial value is set to 0 and no validity
     * informaiton is available).
     * \param isDataEvent True if this is an event data monitored item.
     * \param typeId The data type of the event data monitored item.
     */
    explicit ManagedDataValue(const bool& isDataEvent, const UA_UInt32& typeId);
    ~ManagedDataValue();
    [[nodiscard]] bool hasValue() const { return _val.hasValue; };

    /**
     * Moves ownership to the new ManagedDataValue.
     * The internal UA_DataVale of 'other' will not be cleared.
     */
    ManagedDataValue& operator=(ManagedDataValue&& other) noexcept;

    /**
     * Copy Variant. Takes the ownership of the Variant - the internal  UA_DataValue will be cleared.
     */
    void copyVariant(const UA_Variant& src, const std::string& dataRange);
    [[nodiscard]] void* getValue() const { return _val.value.data; }
    [[nodiscard]] UA_Variant* getVariant() { return &_val.value; }
    [[nodiscard]] UA_DateTime getSourceTime() const { return _val.sourceTimestamp; }
    [[nodiscard]] UA_StatusCode getStatus() const { return _val.status; }
    /**
     * Force clearing the UA_DataValue on destruction.
     */
    void clearDataOnDestruction() { _clearData = true; };

   private:
    UA_DataValue _val{};    ///< Data to be managed by this wrapper
    bool _clearData{false}; ///< If true the UA_DataValue _val is cleared on destruction
    void prepare();
  };
} // namespace ChimeraTK