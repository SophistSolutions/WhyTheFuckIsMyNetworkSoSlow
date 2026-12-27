/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _WhyTheFuckIsMyNetworkSoSlow_BackendApp_WebServices_WSImpl_h_
#define _WhyTheFuckIsMyNetworkSoSlow_BackendApp_WebServices_WSImpl_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Frameworks/WebServer/ConnectionManager.h"

#include "IWSAPI.h"

/**
 *
 */

namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices {

    using Containers::Collection;
    using Containers::Sequence;

    /**
     *  Implementation of WebService calls.
     */
    class WSImpl final : public IWSAPI {
    public:
        /**
         * Function that can be called safely on a webserver connection-manager
         */
        using WithWebServerCallbackType = function<void (const Stroika::Frameworks::WebServer::ConnectionManager&)>;

        /**
         *  How listening for http and for https went - each as InstanceSettings' field of the same name reports it
         */
        struct WebServerStatus {
            optional<String>                  fWebServerProblem;
            optional<InstanceSettings::HTTPS> fHTTPS;
        };

    public:
        /**
         *  WSImpl may need access to webserver connection managers (const API access) occasionally, so provide in
         *  controlled way that can work with locking if needed; note effectively same as passing in ConnectionManager&s,
         *  except that the caller might want to control when each ConnectionManager& is referenced (e.g. locking).
         *
         *  forEachWebServer calls its argument for each connection manager that is running: http's, https's, or both.
         */
        WSImpl (function<void (const WithWebServerCallbackType&)> forEachWebServer, function<WebServerStatus ()> getWebServerStatus);

    public:
        virtual ~WSImpl () override = default;

    public:
        virtual About                                                          GetAbout () const override;
        virtual HealthStatus                                                   healthcheck_GET () const override;
        virtual tuple<Memory::BLOB, optional<DataExchange::InternetMediaType>> GetBLOB (const GUID& guid) const override;
        virtual Sequence<String> GetDevices (const optional<Set<GUID>>& ids, const optional<DeviceSortParameters>& sort) const override;
        virtual Sequence<Device> GetDevices_Recurse (const optional<Set<GUID>>& ids, const optional<DeviceSortParameters>& sort) const override;
        virtual tuple<Device, Duration>      GetDevice (const String& id) const override;
        virtual Sequence<History::DeviceRow> GetDeviceHistory (const String& id) const override;
        virtual void PatchDevice (const String& id, const DataExchange::JSON::Patch::OperationItemsType& patchDoc) const override;
        virtual Sequence<String>              GetNetworks (const optional<Set<GUID>>& ids) const override;
        virtual Sequence<Network>             GetNetworks_Recurse (const optional<Set<GUID>>& ids) const override;
        virtual tuple<Network, Duration>      GetNetwork (const String& id) const override;
        virtual Sequence<History::NetworkRow> GetNetworkHistory (const String& id) const override;
        virtual void PatchNetwork (const String& id, const DataExchange::JSON::Patch::OperationItemsType& patchDoc) const override;
        virtual Collection<String>                     GetNetworkInterfaces () const override;
        virtual Collection<NetworkInterface>           GetNetworkInterfaces_Recurse () const override;
        virtual tuple<NetworkInterface, Duration>      GetNetworkInterface (const String& id) const override;
        virtual Sequence<History::NetworkInterfaceRow> GetNetworkInterfaceHistory (const String& id) const override;
        virtual Sequence<Measurements::Day>            GetMeasurements (const optional<Time::Date>& day) const override;
        virtual Sequence<Measurements::Day>    GetDeviceMeasurements (const String& id, const optional<Time::Date>& day) const override;
        virtual Sequence<Measurements::Day>    GetNetworkMeasurements (const String& id, const optional<Time::Date>& day) const override;
        virtual Sequence<Measurements::Recent> GetRecentMeasurements () const override;
        virtual Sequence<Measurements::Recent> GetDeviceRecentMeasurements (const String& id) const override;
        virtual Sequence<Measurements::Recent> GetNetworkRecentMeasurements (const String& id) const override;
        virtual Measurements::Health           GetNetworkHealth (const String& id) const override;
        virtual Sequence<Measurements::PastHealth> GetNetworkPastHealth (const String& id, const optional<Time::Date>& day) const override;
        virtual Sequence<Event>                    GetEvents (const optional<GUID>& network) const override;
        virtual Event                              PostEvent (const Event& event) const override;
        virtual Event                              PutEvent (const String& id, const Event& event) const override;
        virtual void                               DeleteEvent (const String& id) const override;
        virtual Settings                           GetSettings () const override;
        virtual Settings                           PutSettings (const Settings& settings) const override;
        virtual InstanceSettings                   GetInstanceSettings () const override;
        virtual double                             Operation_Ping (const String& address) const override;
        virtual Operations::TraceRouteResults Operation_TraceRoute (const String& address, optional<bool> reverseDNSResults) const override;
        virtual Duration                      Operation_DNS_CalculateNegativeLookupTime (optional<unsigned int> samples) const override;
        virtual Operations::DNSLookupResults  Operation_DNS_Lookup (const String& name) const override;
        virtual double                        Operation_DNS_CalculateScore () const override;
        virtual DataExchange::VariantValue    Operation_Scan_FullRescan (const String& deviceID) const override;
        virtual DataExchange::VariantValue    Operation_Scan_Scan (const String& addr) const override;

    private:
        struct Rep_;

    private:
        shared_ptr<Rep_> fRep_;
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "WSImpl.inl"

#endif /*_WhyTheFuckIsMyNetworkSoSlow_BackendApp_WebServices_WSImpl_h_*/
