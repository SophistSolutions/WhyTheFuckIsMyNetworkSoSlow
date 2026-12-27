/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _WhyTheFuckIsMyNetworkSoSlow_BackendApp_WebServices_IWSAPI_h_
#define _WhyTheFuckIsMyNetworkSoSlow_BackendApp_WebServices_IWSAPI_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

#include "Stroika/Foundation/Common/GUID.h"
#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/DataExchange/InternetMediaType.h"
#include "Stroika/Foundation/DataExchange/JSON/Patch.h"

#include "Model.h"

/**
 *
 */

namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices {
    using namespace Model;

    using Containers::Collection;
    using Containers::Sequence;
    using Stroika::Foundation::Common::GUID;
    using Traversal::Iterable;

    /**
     */
    class IWSAPI {
    protected:
        IWSAPI () = default;

    public:
        IWSAPI (const IWSAPI&) = delete;
        virtual ~IWSAPI ()     = default;

    public:
        /**
         *  curl  http://localhost/api/v1/about
         */
        virtual About GetAbout () const = 0;

    public:
        /**
         */
        virtual HealthStatus healthcheck_GET () const = 0;

    public:
        /**
         *  curl  http://localhost/api/v1/blob/{guid}
         */
        virtual tuple<Memory::BLOB, optional<DataExchange::InternetMediaType>> GetBLOB (const GUID& guid) const = 0;

    public:
        /**
         *  curl  http://localhost/api/v1/devices
         * 
         *      GetDevice(id) API second value in tuple is TTL
         */
        virtual Sequence<String> GetDevices (const optional<Set<GUID>>& ids = nullopt, const optional<DeviceSortParameters>& sort = {}) const = 0;
        virtual Sequence<Device> GetDevices_Recurse (const optional<Set<GUID>>& ids = nullopt, const optional<DeviceSortParameters>& sort = {}) const = 0;
        virtual tuple<Device, Duration>      GetDevice (const String& id) const                                          = 0;
        virtual Sequence<History::DeviceRow> GetDeviceHistory (const String& id) const                                   = 0;
        virtual void PatchDevice (const String& id, const DataExchange::JSON::Patch::OperationItemsType& patchDoc) const = 0;

    public:
        /**
         *  curl  http://localhost/api/v1/networks
         * 
         *      GetNetwork(id) API second value in tuple is TTL
         */
        virtual Sequence<String>              GetNetworks (const optional<Set<GUID>>& ids = nullopt) const                = 0;
        virtual Sequence<Network>             GetNetworks_Recurse (const optional<Set<GUID>>& ids = nullopt) const        = 0;
        virtual tuple<Network, Duration>      GetNetwork (const String& id) const                                         = 0;
        virtual Sequence<History::NetworkRow> GetNetworkHistory (const String& id) const                                  = 0;
        virtual void PatchNetwork (const String& id, const DataExchange::JSON::Patch::OperationItemsType& patchDoc) const = 0;

    public:
        /**
         *  curl  http://localhost/api/v1/network-interfaces
         * 
         *      GetNetworkInterface(id) API second value in tuple is TTL
         */
        virtual Collection<String>                     GetNetworkInterfaces () const                       = 0;
        virtual Collection<NetworkInterface>           GetNetworkInterfaces_Recurse () const               = 0;
        virtual tuple<NetworkInterface, Duration>      GetNetworkInterface (const String& id) const        = 0;
        virtual Sequence<History::NetworkInterfaceRow> GetNetworkInterfaceHistory (const String& id) const = 0;

    public:
        /**
         *  The day documents of every measurement series measured on day (UTC; today if omitted) - today's up to the last
         *  store, every 30 seconds
         */
        virtual Sequence<Measurements::Day> GetMeasurements (const optional<Time::Date>& day) const = 0;

    public:
        /**
         *  Of GetMeasurements (day), those of the series that measure the device id names
         *  (IntegratedModel::Mgr::GetDeviceMeasurementDays)
         */
        virtual Sequence<Measurements::Day> GetDeviceMeasurements (const String& id, const optional<Time::Date>& day) const = 0;

    public:
        /**
         *  Of GetMeasurements (day), those of the series measured on the network id names
         *  (IntegratedModel::Mgr::GetNetworkMeasurementDays)
         */
        virtual Sequence<Measurements::Day> GetNetworkMeasurements (const String& id, const optional<Time::Date>& day) const = 0;

    public:
        /**
         *  Every measurement series' samples of the last hour - each probe's round-trip time, each value read from the OS:
         *  finer than the day documents' intervals, and the interval in progress too. Kept in memory: none from before WTF
         *  started.
         */
        virtual Sequence<Measurements::Recent> GetRecentMeasurements () const = 0;

    public:
        /**
         *  Of GetRecentMeasurements (), those of the series that measure the device id names (as GetDeviceMeasurements)
         */
        virtual Sequence<Measurements::Recent> GetDeviceRecentMeasurements (const String& id) const = 0;

    public:
        /**
         *  Of GetRecentMeasurements (), those of the series measured on the network id names (as GetNetworkMeasurements)
         */
        virtual Sequence<Measurements::Recent> GetNetworkRecentMeasurements (const String& id) const = 0;

    public:
        /**
         *  How the network id names is doing now: each hop on the way out, and each device watched on it, judged from the
         *  last 15 minutes' probes against its usual (IntegratedModel::Mgr::GetNetworkHealth)
         */
        virtual Measurements::Health GetNetworkHealth (const String& id) const = 0;

    public:
        /**
         *  How that network was doing on day (UTC) - the last 24 hours, if missing: each quarter of an hour it was measured in,
         *  oldest first (IntegratedModel::Mgr::GetNetworkPastHealth)
         */
        virtual Sequence<Measurements::PastHealth> GetNetworkPastHealth (const String& id, const optional<Time::Date>& day) const = 0;

    public:
        /**
         *  curl  http://localhost/api/v1/events
         *      what the user says happened (Event), oldest first - only what is about this network, or about all, if one is given
         */
        virtual Sequence<Event> GetEvents (const optional<GUID>& network = nullopt) const = 0;

    public:
        /**
         *  Adds an event, under an ID of its own, and returns it as stored - or throws ClientErrorException, saying what is
         *  wrong with it
         */
        virtual Event PostEvent (const Event& event) const = 0;

    public:
        /**
         *  Replaces the event with this ID, as PostEvent adds one - status 404 if there is none
         */
        virtual Event PutEvent (const String& id, const Event& event) const = 0;

    public:
        /**
         *  Removes the event with this ID - status 404 if there is none
         */
        virtual void DeleteEvent (const String& id) const = 0;

    public:
        /**
         *  curl  http://localhost/api/v1/settings
         *      the settings kept in the database - the defaults, if none are stored
         */
        virtual Settings GetSettings () const = 0;

    public:
        /**
         *  Stores settings, and puts them into effect - or throws ClientErrorException, saying what is wrong with them
         */
        virtual Settings PutSettings (const Settings& settings) const = 0;

    public:
        /**
         *  curl  http://localhost/api/v1/settings/instance
         *      this instance's settings, from AppSettings.json - read-only
         */
        virtual InstanceSettings GetInstanceSettings () const = 0;

    public:
        /**
         *  curl  http://localhost/api/v1/operations/ping
         *      return time to ping, or throw on failure
         */
        virtual double Operation_Ping (const String& address) const = 0;

    public:
        /**
         *  curl  http://localhost/api/v1/operations/ping
         *      return time to ping, or throw on failure
         */
        virtual Operations::TraceRouteResults Operation_TraceRoute (const String& address, optional<bool> reverseDNSResults = {}) const = 0;

    public:
        /**
         *  curl  http://localhost/api/v1/operations/dns/calculate-negative-lookup-time
         */
        virtual Time::Duration Operation_DNS_CalculateNegativeLookupTime (optional<unsigned int> samples = {}) const = 0;

    public:
        /**
         *  curl  http://localhost/api/v1/operations/dns/lookup
         */
        virtual Operations::DNSLookupResults Operation_DNS_Lookup (const String& name) const = 0;

    public:
        /**
         *  curl  http://localhost/api/v1/operations/dns/calculate-score
         */
        virtual double Operation_DNS_CalculateScore () const = 0;

    public:
        /**
         *  curl  http://localhost/api/v1/operations/scan/FullRescan?deviceID=ID
         *
         *  Returns false if it could not: WTF has not seen the device since it started.
         */
        virtual DataExchange::VariantValue Operation_Scan_FullRescan (const String& deviceID) const = 0;

    public:
        /**
         *  curl  http://localhost/api/v1/operations/scan/Scan?addr=addr
         *  note - addr may be DNS name or ip address.
         */
        virtual DataExchange::VariantValue Operation_Scan_Scan (const String& addr) const = 0;
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "IWSAPI.inl"

#endif /*_WhyTheFuckIsMyNetworkSoSlow_BackendApp_WebServices_IWSAPI_h_*/
