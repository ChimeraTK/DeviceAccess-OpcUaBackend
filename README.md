# DeviceAccess-OPC-UA-Backend

[![License](https://img.shields.io/badge/license-LGPLv3-blue.svg)](https://www.gnu.org/licenses/lgpl-3.0.html)
[![DOI](https://rodare.hzdr.de/badge/DOI/10.14278/rodare.3254.svg)](https://doi.org/10.14278/rodare.3254)
![Supported Platforms][api-platforms]

[api-platforms]: https://img.shields.io/badge/platforms-linux%20-blue.svg "Supported Platforms"


This backend uses the opcua client from open62541. The version of open62541 is the same as the one used in the ControlsystemAdapter-OPC-UA. 
`port` is a required parameter in the device mapping file and the syntax in the device mapping file is as following:
       
      # using target name 
      test (opcua:localhost?port=16664)
      # using target ip
      test (opcua:127.0.0.1?port=16664)

## Optional parameters

The following optional parameters are supported and default values are indicated:
  - `map`
  - `username`
  - `password`
  - `publishingInterval=500.0`
  - `connectionTimeout=5000`
  - `rootNode`
  - `logLevel=info`
  - `certificate`
  - `privateKey`
  - `trustAny=false`
  - `trustListFolder`
  - `revocationListFolder`
  - `cacheFile`
 
Detailed information about the parameters are given in the following.

### Encryption and security settings

If authentication should be used when connecting to a server use optional device mapping parameters `username` and `password`.
For an encrypted connection use `certificate` and `privateKey`. If you want to disable the server certificate validation set `trustAny=true`. 
In that case `trustListFolder` and `revocationListFolder` settings are ignored.
Else you need to set `trustListFolder` to a directory that includes the server certificate. If certificate authorities are used consider also setting `revocationListFolder` to a directory that includes the revocation lists.

### Logging level

The logging severity level of the client can be set using `logLevel`. Supported log levels are:
  - `trace`
  - `debug`
  - `info`
  - `warning`
  - `error`
  - `fatal`

### Connection settings

The parameter `publishingInterval` is relevant for asynchronous reading. It defines the shortest update time of the backend given in ms.
Server side data updates that happen faster than the publishing interval will not be seen by the backend. The unit of the publishing interval is ms and in case no publishing interval is given a publishing of 500ms is used. No queues are used on the backend side!

If the connection to the server is lost the backend will try to recover the connection after a specified timeout. The default timeout is 5000ms.
This can be changed using the backend parameter `connectionTimeout` and passing the desired timeout in milli seconds.

### Node selection

The backend can be used in two different ways:

- Automatic catalog creation via browsing the server (only works for ChimeraTK OPC-UA servers) &rarr; use `test (opcua:localhost?port=16664)` in the device mapping file

For the automatic catalog creation it is possible to only consider subdirectories. This is possible by using the mapping parameter `rootNode`.
The `rootNode` is given as `namespace:directoryName`, e.g. `1:Test/ControllerDir`. Pay attention that node names of directories always include "Dir" at the end.

- Manual catalog creation via map file &rarr; use `test (opcua:localhost?port=16664&map=mymap.map)` in the device mapping file

For manual catalog creation the mapping parameter `rootNode` can be used to prepend a root directory name to the entries in the given map file.
If e.g. one wants to use a single map file for different servers, that differ in the root folder name this feature can be used.
Consider variable `serverA/test` of a server and `serverB/test` of another server. In that case a common map file can be used mapping `test` 
and the parameter `rootNode=serverA` and `rootNode=serverB` can be used as mapping parameter.

### Cache file

If a cache file is to be used it needs to be given using the parameter `cacheFile`. It allows e.g. to use the backend even if the connection to the target server fails. If no cache file is used in that case an exception would be thrown. 

If the backend is opened without an existing cache file, the register catalogue will be created normally by browsing or if a map file is given by reading the PVs from the map file. This means in that case an exception will be thrown even if the `cacheFile` parameter is used in case no connection can be established to the target server and the cache file does not yet exist. 
If the register catalogue could be created the cache file will be created at the given location with the given name. 
When the backend is opened next time the cache file will be used to set up the register catalogue. If no connecting to the target server can be established the device will go to an error state and the backend will try to recover the device periodically.  

In case it is not possible to connect to the target server but you need to start the backend you can create the cache file manually. 
In case the PV tree of the target server changed and you need to update the cache file it is recommended to simply remove the cache file, which will cause a recreation on next backend start.

The cache file can not be created from the map file, because the map file only includes basic information needed to identify nodes. Additional information needed to set up the register catalogue, like data type or access permissions, are collected directly from the server and stored in the cache file.

## Map file based catalog creation

### XML version

The XML scheme is defined in [opcua_map.xsd](xmlschema/opcua_map.xsd). It includes also comments on the individual parameters.
The legacy example in the xml style looks as follows:

    <?xml version="1.0"?>
    <ctk:opcua_map xmlns:ctk="https://github.com/ChimeraTK/DeviceAccess-OpcUaBackend">
      <!-- String name ID example to subscribe the node ns=1;s=/dir/var1. The name in the Device will result in "/dir/var1">
      <pv ns="1" >/dir/var1</pv>
      <!-- Integer node ID example to subscribe the node ns=1;i=123. The name in the Device will result in "123">
      <pv ns="1">123</pv>
      <!-- String node ID example to subscribe the node ns=1;s=/dir/var1. The name in the Device will result in "var1">
      <pv ns="1" name="var1">/dir/var1</pv>
      <!-- Integer node id example to subscribe the node ns=1;i=123. The name in the Device will result in "var2-->
      <pv ns="1" name="var2">123</pv>
      <!-- Select the second element of the subscribed array -->
      <pv range="2" ns="1" name="Test/singleElement">array</pv>
      <!-- Select elements 2-5 of the subscribed array -->
      <pv range="2:5" ns="1" name="Test/arraySubset">array</pv>
      <event isChimeraTKEvent="false" queueSize="100">
        <!-- Optional source node (default: i:2253) -->
        <sourceNode ns="0">2253</sourceName>
        <targetName>Dummy/events/arbitraryEventWithData</targetName>
        <!-- Optional filter WHERE clause. Resulting filter: SELECT /Time, /DataFieldInt32, /DataFieldDouble WHERE /SourceName == String "Test/event" -->
        <filter>/SourceName == String "Test/event"</filter>
        <data>
          <!-- Optional read data fields from the event. Datafields are automatically selected (see above SELECT /DataFieldInt32 and /DataFieldDouble) -->
          <field targetName="Dummy/events/DataFieldInt32" type="6">DataFieldInt32</field>
          <field targetName="Dummy/events/DataFieldDouble" type="11">DataFieldDouble</field>
        </data>
      </event>
      <!-- If subscribing to events emitted by a server based on the ChimeraTK-ControlSystemAdapter-OPCUAAdapter no filter is required.
      Events are filtered automatically based on the source name that is required to match the target name. 
      Internally the filter `SELECT /Time, Validity WHERE /SourceName == String "targetName"` is used. 
      The validity is forwarded from the event to the device register. -->
      <event isChimeraTKEvent="true" queueSize="100">
        <!-- Target name has to match the event source name of the event. 
            In order to rename consider using the logical name mapping backend. -->
        <targetName>Dummy/events/ctkEvent</targetName>
      </event>      
    </ctk:opcua_map>

The last two pv mappings for `array` include a range.
**This feature and the event mappings are only available using the xml based map file.**

### Events

In order to subscribe to events a map file needs to be used, because concrete events and the according event data can not be browsed. E.g. the source name of an event is only known once it is received. By browsing it is only possible to know that a field `SourceName` will be available. For simplicity, it is possible to subscribe to ChimeraTK events (see second example in the mapfile above). In that case only the target name needs to be specified. It needs to match the source name of the event emitted by the server and the corresponding register name in the backend is equal to the source name. If creating non void type register accessors from such a register the value corresponds to the validity data that is part of events send by ChimeraTK servers that use the OPC UA control system adapter. The `queueSize` (default: 100) parameter defines the event queue size on the server side. If there is a  queue overflow on the server side events are lost and an according event is fired, which results in a warning message on the backend side. 

When subscribing to arbitrary events more information is needed:
- sourceNode: The node where the events are received (default: i=2253)
- targetName: The name of the register created in the register catalog.
- filter: Optional filter `WHERE` clause used to select specific events, e.g. based on the source name. It is not necessary to include `SourceName` in the `SELECT` part of the filter just to filter events based on the `SourceName`. The `SELECT` part defines, which information is send to the backend (OPC UA client) and can be evaluated, such as data fields (see below)
- data: Events can carry data. If data fields are specified corresponding registers are added to the register catalog (with an according register name specified by `targetName`) in addition to the event itself. For each data register the data type needs to be specified. Here only base data types, as in case of the process variables, are supported. Each data field is automatically added to the `SELECT` part of the filter.


### Legacy version
This options is useful when connecting to servers with many process variables. No browsing is done in that case and therefor no load is put on the target server.
The map file syntax is as following:

    #Sting node id       Namespace id
    /dir/var1            1
    #Numeric node id     Namespace id
    123                  1
    #New Name   Sting node id      Namespace id
    var1        /dir/var1          1
    #New name   Numeric node id    Namespace id
    var2        123                1 

In case a numeric id is used and no new name is given it will appear with the register path: /numeric/id.




## Technical details

### Behavior after server restart

During the development, the reconnection after a connection error was tested. This was done by killing the server the backend was connected to. After, the server was restarted. On the backend side the client read server data very fast for 5 times and the result was always 0.
The 5 subsequent reads happen, because there is a full queue of read triggers. The que was filled during the server was down by the PeriodicTrigger module that was used in the test. After the client recovered from the error state this queue was emptied first. 
After, periodic triggers from the PeriodicTrigger module followed as expected and correct values were read from the server. 

The read value of 0 did not result e.g. from the client connection being not fully set up. But this is the initial register value after starting a ChimeraTK server. Thus, the opc ua server was opened but the application did not reach the first mainLoop during the first backend reads. So value of 0 read from the server via the backend is correct. 
