// SPDX-FileCopyrightText: Helmholtz-Zentrum Dresden-Rossendorf, FWKE, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later
#pragma once
/*
 * SubscriptionManager.h
 *
 *  Created on: Dec 17, 2020
 *      Author: Klaus Zenker (HZDR)
 */
#include "OPC-UA-Backend.h"
#include "OPC-UA-Connection.h"

#include <open62541/plugin/log_stdout.h>
#include <open62541/types.h>

#include <atomic>
#include <deque>
#include <map>
#include <mutex>
#include <thread>
#include <vector>

namespace ChimeraTK {
  class OpcUABackendRegisterAccessorBase;

  /**
   * Struct used to store all information about a backend subscription, which is a monitored item belonging to a OPC UA
   * subscription in terms of OPC UA.
   */
  struct MonitorItem {
    UA_NodeId node;                                           ///< Node id of the process variable to be monitored
    std::vector<OpcUABackendRegisterAccessorBase*> accessors; ///< Pointer to the accessors using this item
    UA_UInt32 id{0};            ///< ID of the monitored item that belongs to the subscription
    bool active{false};         ///< If active the data is updated by the callback function
    bool isMonitored{false};    ///< If true it is already added to the subscription as monitored item
    bool hasException{false};   ///< True if exception is thrown by a certain item and used to avoid sending exception
                                ///< twice in deactivateAllAndPushException
    std::string browseName;     ///< browseName - used to compare monitored items -> \ToDo: use NodeStore?!
    bool isEvent{false};        ///< True if this is an event monitored item
    bool isDataEvent{false};    ///< True if this is data of an event monitored item
    UA_EventFilter eventFilter; ///< Event filter for events
    std::map<std::string, std::vector<OpcUABackendRegisterAccessorBase*>>
        eventFields;       ///< Map of event fields and corresponding accessors
    uint32_t queueSize{1}; ///< Queue size for the monitored item

    MonitorItem(const std::string& browseName, const UA_NodeId& node, OpcUABackendRegisterAccessorBase* accessor,
        const uint32_t& queueSize = 1, const UA_EventFilter& filter = UA_EventFilter{}, bool isEvent = false,
        bool isDataEvent = false);
    friend bool operator==(const MonitorItem& lhs, const MonitorItem& rhs) {
      if(lhs.isEvent && rhs.isEvent) {
        return UA_EventFilter_equal(&lhs.eventFilter, &rhs.eventFilter);
      }
      return lhs.browseName == rhs.browseName;
    }
    bool operator==(const UA_EventFilter& other) const { return UA_EventFilter_equal(&eventFilter, &other); }
    bool operator==(const std::string& other) const { return browseName == other; }
  };

  /**
   * Class handling the OPC UA subscriptions and monitored items.
   *
   * So far only one subscription is used and all ctk subscriptions of BackendAccessors are monitored items to this
   * subscription.
   */
  class OPCUASubscriptionManager {
   public:
    explicit OPCUASubscriptionManager(std::shared_ptr<OPCUAConnection> connection);
    ~OPCUASubscriptionManager();

    static void deleteSubscriptionCallback(UA_Client* client, UA_UInt32 subscriptionId, void* subscriptionContext);

    /**
     * Enable pushing values to the TransferElement future queue in the OPC UA callback function.
     *
     * \remark Holds item lock.
     */
    void activate();

    /**
     * Disable pushing values to the TransferElement future queue in the OPC UA callback function.
     * \ToDo: Should the following actions really be part of that method?
     * Unsubscribe all PVs from the OPC UA subscription.
     * Stop the runClient loop in case it was active.
     * To work again a resetClient is required.
     *
     * \remark This method is called when holding the client lock
     */
    void deactivate();

    /**
     * Push exception to the TransferElement future queue and call deactivate(True) keeping the _item list.
     * This is used in the responseHandler and when calling setException.
     *
     * \remark This method is called when holding the client lock
     */
    void deactivateAllAndPushException(const std::string& message = "Exception reported by another accessor.");

    /**
     * Remove a the current subscription.
     */
    void removeSubscription();

    //    template<typename UAType, typename CTKType>
    //    void subscribe(const UA_NodeId& id, OpcUABackendRegisterAccessor<UAType, CTKType>* accessor);

    /**
     * Store all accessors that are supposed to be used with the OPC UA subscription.
     * In case the subscription is already created (device was opened) monitored items are added to the subscription.
     * In case asyncRead was already activated in the Device also activate is called and pushing to the TransferElement
     * future queue is enabled.
     * \param browseName The browse name of the node to be monitored.
     * \param node The node ID of the node to be monitored. The source node in case of events.
     * \param accessor The accessor to be used for the monitored item.
     * \param queueSize The queue size for the monitored item.
     * \param eventFilter The event filter to be used for the monitored item.
     * \param isEvent True if this is an event monitored item.
     * \param isEventData True if this is an event data monitored item.
     *
     *  \remark Holds item lock.
     */
    void subscribe(const std::string& browseName, const UA_NodeId& node, OpcUABackendRegisterAccessorBase* accessor,
        const uint32_t& queueSize, const UA_EventFilter& eventFilter, bool isEvent = false, bool isEventData = false,
        const UA_UInt32& typeId = 0);

    void unsubscribe(const std::string& browseName, OpcUABackendRegisterAccessorBase* accessor);

    /**
     * Start the thread that updates data of accessors.
     */
    void start();

    /**
     * Listen on the network and update accessors via the responseHandler. It is launched in a separate thread in start().
     *
     * \remark This method is called when holding the client lock
     */
    void runClient();

    void prepare();

    /// callback function for the client

    static void eventHandler(
        UA_Client*, UA_UInt32 subId, void*, UA_UInt32 monId, void* monContext, const UA_KeyValueMap eventFields);
    //    template <typename UAType>
    static void responseHandler(
        UA_Client* client, UA_UInt32 subId, void* subContext, UA_UInt32 monId, void* monContext, UA_DataValue* value);

    bool isRunning() { return _run; }

    [[nodiscard]] bool isAsyncReadActive() const { return _asyncReadActive; };

    // Report an exception to the subscription manager. E.g. thrown by the RegisterAccessor.
    void setExternalError(const std::string& browseName);

    std::mutex mutex; ///< Mutex used to protect writing non atomic member variables of items in the _items vector (can
                      ///< not use atomic because we put it into a vector of unknown size)

    /*
     *  To keep asynchronous services alive (e.g. renew secure channel,...) the client needs
     *  to call UA_run_iterate all the time, which is done in this thread.
     */
    std::unique_ptr<std::thread> opcuaThread{nullptr};

    /*
     *  This is necessary if the client connection is reset.
     *  It will clear the subscription map and reset the MonitorItem status,
     *  such that they will be added as monitored items again when calling addMonitoredItems.
     *
     *  \remark Holds item lock.
     */

    void resetMonitoredItems();

    [[nodiscard]] UA_UInt32 getSubscriptionID() const { return _subscriptionID; }

    /**
     * Method called in the callback function deleteSubscriptionCallback
     */
    void setInactive() {
      _subscriptionActive = false;
      _subscriptionID = 0;
    }

    /**
     * Stop the thread running UA_Client_run_iterate.
     */
    void stopClientThread();

   private:
    /**
     * Here the items are registered to the server by the client.
     * This is to be called after the client is set up.
     * Called in activateAsyncRead()
     *
     * \remark It holds the client lock and item lock.
     */
    void addMonitoredItems();

    /**
     * Set up the subscription.
     * It is called by setClient().
     *
     * \remark This method holds the client lock.
     */
    void createSubscription();

    std::atomic<bool> _run{false};
    std::atomic<bool> _subscriptionActive{false};
    std::atomic<bool> _subscriptionNeedsToBeRemoved{false};
    bool _asyncReadActive{false};

    std::shared_ptr<OPCUAConnection> _connection;

    UA_UInt32 _subscriptionID{0};

    // List of items to be monitored
    std::deque<MonitorItem> _items;

    /*
     *  map that links a monitoredItemId to the corresponding MonitoredItem in _items.
     *  This is needed because when adding MonitorItems to _items the monitoredItemIds are not known.
     *  Only after activate is called the monitoredItemIds are known. A map is used to allow fast
     *  access in the responseHandler. Else one would have to search in _items for the item with the correct
     *  monitoredItemId.
     */
    std::map<UA_UInt32, MonitorItem*> subscriptionMap;

    /*
     *  Send exception to all accessors via the future queue.
     * \remark Holds item lock.
     */
    void handleException(const std::string& message);
  };
} // namespace ChimeraTK
