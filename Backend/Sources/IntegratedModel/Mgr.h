/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _WhyTheFuckIsMyNetworkSoSlow_BackendApp_IntegratedModel_Mgr_h_
#define _WhyTheFuckIsMyNetworkSoSlow_BackendApp_IntegratedModel_Mgr_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

#include <optional>

#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Containers/Sequence.h"

#include "../WebServices/Model.h"

/**
 *  Wrapper on the discovered devices and networks, as well as persistence and rollup.
 */
namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::IntegratedModel {

    using namespace std;

    using Stroika::Foundation::Containers::Collection;
    using Stroika::Foundation::Containers::Sequence;
    using Stroika::Foundation::Time::Duration;

    using WebServices::Model::Device;
    using WebServices::Model::DeviceCollection;
    using WebServices::Model::Network;
    using WebServices::Model::NetworkAttachmentInfo;
    using WebServices::Model::NetworkCollection;
    using WebServices::Model::NetworkInterface;
    using WebServices::Model::NetworkInterfaceCollection;
    namespace History      = WebServices::Model::History;
    namespace Measurements = WebServices::Model::Measurements;

    /**
     *  Wrapper on the discovered devices and networks, as well as persistence. It adds its own IDs, separate
     *  from discovered ids (and map them and provide apis to adjust mapping).
     * 
     *  This is where all the object identity logic and rollup logic lies.
     * 
     *  \note Alias: Could have been called RollupManager
     * 
     *  This delegates to the layer that does database storage, and discovery. And it provides access to settings
     *  that configure how rollup is done.
     * 
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
     */
    class Mgr {
    private:
        Mgr ()           = default;
        Mgr (const Mgr&) = delete;

    public:
        /**
         *  At most one such object may exist. When it does, the IntegratedModel is active and usable. Its illegal to call otherwise.
         */
        struct Activator {
            Activator ();
            ~Activator ();
        };

    public:
        static Mgr sThe;

    public:
        /**
         */
        nonvirtual Sequence<Device> GetDevices () const;

    public:
        /**
         *  The rolled up device with this ID - nullopt if there is none, not an exception
         */
        nonvirtual optional<Device> GetDevice (const Common::GUID& id, optional<Duration>* ttl = nullptr) const;

    public:
        /**
         *  The rolled up device of the machine WTF runs on, which every measurement is from - nullopt until the database
         *  has loaded, and until Discovery has found it
         */
        nonvirtual optional<Common::GUID> GetThisDeviceID () const;

    public:
        /**
         *  The history of the rolled up device with this ID (History::Row), most recently seen first - nullopt if there is no
         *  such device
         */
        nonvirtual optional<Sequence<History::DeviceRow>> GetDeviceHistory (const Common::GUID& id) const;

    public:
        /**
         *  If there are no user overrides (or the id is invalid) this will return nullopt.
         */
        nonvirtual optional<Device::UserOverridesType> GetDeviceUserSettings (const Common::GUID& id) const;

    public:
        /**
         *  if the id is invalid, this will throw (id refers to a rolled up object id). If settings are nullopt, this
         *  clears the user settings.
         */
        nonvirtual void SetDeviceUserSettings (const Common::GUID& id, const std::optional<Device::UserOverridesType>& settings);

    public:
        /**
         *  For the given id, which can be a rolledup or aggregated device id, return the corresponding
         *  dynamic device id, if any. Can return nullopt if none found.
         */
        nonvirtual std::optional<Common::GUID> GetCorrespondingDynamicDeviceID (const Common::GUID& id) const;

    public:
        /**
         */
        nonvirtual Sequence<Network> GetNetworks () const;

    public:
        /**
         *  The rolled up network with this ID, or that the user merged the network with this ID into - nullopt if there is none
         */
        nonvirtual std::optional<Network> GetNetwork (const Common::GUID& id, optional<Duration>* ttl = nullptr) const;

    public:
        /**
         *  As GetDeviceHistory, for the network GetNetwork (id) returns
         */
        nonvirtual optional<Sequence<History::NetworkRow>> GetNetworkHistory (const Common::GUID& id) const;

    public:
        /**
         *  If there are no user overrides (or the id is invalid) this will return nullopt.
         */
        nonvirtual std::optional<Network::UserOverridesType> GetNetworkUserSettings (const Common::GUID& id) const;

    public:
        /**
         *  if the id is invalid, this will throw (id refers to a rolled up object id). If settings are nullopt, this
         *  clears the user settings.
         */
        nonvirtual void SetNetworkUserSettings (const Common::GUID& id, const std::optional<Network::UserOverridesType>& settings);

    public:
        /**
         */
        nonvirtual Collection<NetworkInterface> GetNetworkInterfaces () const;

    public:
        /**
         *  The rolled up network interface with this ID - nullopt if there is none
         */
        nonvirtual std::optional<NetworkInterface> GetNetworkInterface (const Common::GUID& id, optional<Duration>* ttl = nullptr) const;

    public:
        /**
         *  As GetDeviceHistory, for a network interface
         */
        nonvirtual optional<Sequence<History::NetworkInterfaceRow>> GetNetworkInterfaceHistory (const Common::GUID& id) const;

    public:
        /**
         *  The day documents of every measurement series measured on this day (UTC) - today's up to the last store, every
         *  30 seconds
         */
        nonvirtual Sequence<Measurements::Day> GetMeasurementDays (const Stroika::Foundation::Time::Date& day) const;

    public:
        /**
         *  Of GetMeasurementDays (day), those of the series that measure the device GetDevice (id) returns: a series probing
         *  it - at an address it has on the network the series was measured on - and, for this host's device, what is read
         *  from its OS (Wi-Fi, traffic). Rollup decides, as it decides the device itself, so a merge regroups them too.
         *  nullopt if there is no such device.
         */
        nonvirtual optional<Sequence<Measurements::Day>> GetDeviceMeasurementDays (const Common::GUID&                    id,
                                                                                   const Stroika::Foundation::Time::Date& day) const;

    public:
        /**
         *  As GetDeviceMeasurementDays, those of the series measured on the network GetNetwork (id) returns - probing its
         *  gateways, and the ISP and public hosts through it; and read from this host's interfaces on it
         */
        nonvirtual optional<Sequence<Measurements::Day>> GetNetworkMeasurementDays (const Common::GUID&                    id,
                                                                                    const Stroika::Foundation::Time::Date& day) const;

    public:
        /**
         *  Every measurement series' samples of the last hour - each probe, each value read (Discovery keeps them in memory:
         *  none from before WTF started)
         */
        nonvirtual Sequence<Measurements::Recent> GetRecentMeasurements () const;

    public:
        /**
         *  Of GetRecentMeasurements (), those of the series GetDeviceMeasurementDays would give the device - nullopt if there
         *  is no such device
         */
        nonvirtual optional<Sequence<Measurements::Recent>> GetDeviceRecentMeasurements (const Common::GUID& id) const;

    public:
        /**
         *  Of GetRecentMeasurements (), those of the series GetNetworkMeasurementDays would give the network - nullopt if
         *  there is no such network
         */
        nonvirtual optional<Sequence<Measurements::Recent>> GetNetworkRecentMeasurements (const Common::GUID& id) const;

    public:
        /**
         *  Call after a rescan of a device (Discovery::DevicesMgr::ReScan) asked for by a client: so its next GetDevice shows
         *  what the rescan found.
         */
        nonvirtual void NoteDeviceRescanned () const;

    public:
        /**
         *  How the network GetNetwork (id) returns is doing now, from its GetNetworkRecentMeasurements: each hop on the way
         *  out and each device watched on it, judged against its usual round trip (DBAccess::Mgr::GetRoundTripAverages) - nullopt
         *  if there is no such network
         */
        nonvirtual optional<Measurements::Health> GetNetworkHealth (const Common::GUID& id) const;

    public:
        /**
         *  How that network was doing in each quarter of an hour it was measured in, oldest first, of day (UTC) - of the last 24
         *  hours, if missing. Judged as GetNetworkHealth does, by the usuals of now, so that days compare - but those before an
         *  event that has them learned again (Event::fLearnUsualAgain), by what was usual before it. From the intervals stored
         *  (DBAccess::Mgr::GetRoundTripDays). None until those usuals are gathered, a few minutes after WTF starts - nullopt if
         *  there is no such network
         */
        nonvirtual optional<Sequence<Measurements::PastHealth>> GetNetworkPastHealth (const Common::GUID& id,
                                                                                      const optional<Stroika::Foundation::Time::Date>& day = {}) const;

    public:
        /**
         *  What the user says happened, oldest first - only what is about this network, or about all, if one is given. The
         *  network each is about is the one GetNetwork returns for its ID: the user may have merged it into another since.
         */
        nonvirtual Sequence<WebServices::Model::Event> GetEvents (const optional<Common::GUID>& network = nullopt) const;

    public:
        /**
         *  Stores event, in place of any with its ID
         */
        nonvirtual void StoreEvent (const WebServices::Model::Event& event);

    public:
        nonvirtual void RemoveEvent (const Common::GUID& id);

    public:
        /**
         *  The settings stored in the database - the defaults, if none are
         */
        nonvirtual WebServices::Model::Settings GetSettings () const;

    public:
        /**
         *  Stores settings, and puts them into effect
         *
         *  \req settings.FindProblem () == nullopt
         */
        nonvirtual void SetSettings (const WebServices::Model::Settings& settings);

    public:
        nonvirtual uintmax_t GetDBFileSize () const;
    };
    inline Mgr Mgr::sThe;

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Mgr.inl"

#endif /*_WhyTheFuckIsMyNetworkSoSlow_BackendApp_IntegratedModel_Mgr_h_*/
