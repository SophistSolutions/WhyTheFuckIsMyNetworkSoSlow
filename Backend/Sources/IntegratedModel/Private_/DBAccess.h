/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _WhyTheFuckIsMyNetworkSoSlow_BackendApp_IntegratedModel_Private_DBAccess_h_
#define _WhyTheFuckIsMyNetworkSoSlow_BackendApp_IntegratedModel_Private_DBAccess_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

#include <optional>

#include "Stroika/Foundation/Common/Version.h"
#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/DataExchange/ObjectVariantMapper.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Execution/LazyInitialized.h"
#include "Stroika/Foundation/Execution/Logger.h"
#include "Stroika/Foundation/Execution/Sleep.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/Time/Realtime.h"

#include "../../Common/DB.h"
#include "../../Discovery/Measurements.h"
#include "../../WebServices/Model.h"

/**
 
 */
namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::IntegratedModel::Private_::DBAccess {

    using namespace std;

    using namespace Stroika::Foundation;
    using namespace Stroika::Foundation::Characters;
    using namespace Stroika::Foundation::Common;
    using namespace Stroika::Foundation::Containers;
    using namespace Stroika::Foundation::Database;
    using namespace Stroika::Foundation::Debug;

    using Stroika::Foundation::Common::GUID;
    using Stroika::Foundation::Containers::Collection;
    using Stroika::Foundation::Containers::Sequence;
    using Stroika::Foundation::DataExchange::ObjectVariantMapper;
    using Stroika::Foundation::DataExchange::VariantValue;
    using Stroika::Foundation::Execution::LazyInitialized;
    using Stroika::Foundation::Execution::Synchronized;
    using Stroika::Foundation::IO::Network::CIDR;
    using Stroika::Foundation::IO::Network::InternetAddress;
    using Stroika::Foundation::Time::DateTime;
    using Stroika::Foundation::Time::Duration;

    using WebServices::Model::Device;
    using WebServices::Model::Network;
    using WebServices::Model::NetworkAttachmentInfo;
    using WebServices::Model::NetworkInterface;

    /**
     *  An automatic anchor (Documentation/Design.md, "IDs are anchors"): a device rollup's ID, stored with the hardware
     *  addresses of the device it was first made for - so after a restart the rollup holding them takes the same ID, and
     *  keeps the user settings stored under it. Made by the rollup, never by the user, and stored apart from user settings.
     */
    struct DeviceAnchor {
        GUID        fID;
        Set<String> fHardwareAddresses; ///< a device with any of these is in this anchor's rollup
    };

    /**
     *  What a network interface is, to an identity (NetworkIdentity, NetworkInterfaceIdentity): its link type, but one whose
     *  network lies wholly inside its host (IO::Network::Interface::fHostInternal) is eHostInternal, whatever carries it.
     *
     *  Named as Stroika v3.0d25 named its interface types, and with its classes (PPP a tunnel, cellular other): the
     *  identities stored then hold those names, and a stored identity that no longer matches makes a new rollup, with a new
     *  ID, orphaning the user settings stored under the old one.
     */
    enum class InterfaceKind {
        eLoopback,
        eEthernet,
        eWiFi,
        eTunnel,
        eHostInternal,
        eOther,
    };
    constexpr EnumBounds<InterfaceKind> EnumBoundsOf (InterfaceKind)
    {
        return {InterfaceKind::eLoopback, InterfaceKind::eOther};
    }
    StroikaNaming          EnumNamingRule (InterfaceKind);
    constexpr EnumNameText EnumeratorName (InterfaceKind e, EnumNameText byRule)
    {
        switch (e) {
            case InterfaceKind::eEthernet:
                return "Wired-Ethernet";
            case InterfaceKind::eWiFi:
                return "WIFI";
            case InterfaceKind::eHostInternal:
                return "Device-Virtual-Internal-Network";
            default:
                return byRule;
        }
    }

    /**
     *  n's InterfaceKind: nullopt if neither its type nor whether it is host-internal is known
     */
    optional<InterfaceKind> GetInterfaceKind (const NetworkInterface& n);

    /**
     *  What identifies a network (Documentation/Design.md, "Matching"): the attributes it was seen with, and the interfaces
     *  it was seen through. An empty set is unknown. A network rollup's identity gathers those of the networks rolled into
     *  it, so a value missing from one is filled in from another.
     */
    struct NetworkIdentity {
        Set<CIDR>            fAddressRanges;
        Set<InternetAddress> fGateways;
        Set<String>          fGatewayHardwareAddresses;
        Set<InternetAddress> fExternalAddresses;
        Set<GUID>            fInterfaces;     ///< the rolled up network interfaces it was seen through
        Set<InterfaceKind>   fInterfaceTypes; ///< their kinds - the link type, which picks the rule

        bool operator== (const NetworkIdentity&) const = default;

        /**
         *  Adds what rhs knows
         */
        nonvirtual NetworkIdentity& operator+= (const NetworkIdentity& rhs);
    };

    /**
     *  As DeviceAnchor, for a network rollup: its ID, stored with the identity of the network it was first made for, and
     *  when - a network matching several rollups equally is in the oldest anchor's.
     */
    struct NetworkAnchor {
        GUID            fID;
        NetworkIdentity fIdentity;
        DateTime        fCreatedAt{DateTime::kMin};
    };

    /**
     *  What identifies a network interface (Documentation/Design.md, "Matching"): the ID its operating system gives it, its
     *  type, its burned-in hardware address - not one software chose (docker's, a VM's, Wi-Fi's random one), which may
     *  change - and a host-internal interface's name, which identifies it in place of the ID. nullopt is unknown. An
     *  interface rollup's identity gathers those of the interfaces rolled into it.
     */
    struct NetworkInterfaceIdentity {
        IO::Network::Interface::SystemIDType fPlatformInterfaceID;
        optional<InterfaceKind>              fType;
        optional<String>                     fBurnedInHardwareAddress;
        optional<String>                     fHostInternalName;

        bool operator== (const NetworkInterfaceIdentity&) const = default;

        /**
         *  Adds what rhs knows and this does not
         */
        nonvirtual NetworkInterfaceIdentity& operator+= (const NetworkInterfaceIdentity& rhs);
    };

    /**
     *  As NetworkAnchor, for a network interface rollup
     */
    struct NetworkInterfaceAnchor {
        GUID                     fID;
        NetworkInterfaceIdentity fIdentity;
        DateTime                 fCreatedAt{DateTime::kMin};
    };

    /**
     *  A snapshot (Documentation/Design.md, "Step 2 in detail"): an object as one observer saw it in one run, for as long as
     *  its key - what identifies it - stayed the same. It is updated in place as the object is seen again, and a change of
     *  key starts another. It holds the object as Discovery made it, but for the IDs: its own is the snapshot's, and those
     *  it names - a device's networks and interfaces, a network's interfaces - are of the snapshots current when it was
     *  written.
     */
    template <typename OBJECT>
    struct Snapshot : OBJECT {
        GUID fObserver; ///< the WTF instance that saw it - an ID made with its database
        GUID fRun;      ///< an ID made at each start of WTF
    };
    using DeviceSnapshot           = Snapshot<Device>;
    using NetworkSnapshot          = Snapshot<Network>;
    using NetworkInterfaceSnapshot = Snapshot<NetworkInterface>;

    /**
     *  One day of one measurement series, stored as the API returns it
     */
    using MeasurementDay = WebServices::Model::Measurements::Day;

    /**
     *  What a measurement series measures
     */
    using MeasurementSeries = WebServices::Model::Measurements::Series;

    /**
     *  Something the user says happened
     */
    using Event = WebServices::Model::Event;

    /**
     *  The settings kept in the database (one document)
     */
    using Settings = WebServices::Model::Settings;

    /**
     *  The objects these snapshots hold, without their observer and run - as the rollups read them
     */
    template <typename OBJECT>
    Sequence<OBJECT> GetSnapshotObjects (const Mapping<GUID, Snapshot<OBJECT>>& snapshots);

    /**
     *  Wrapper on Database access all goes in this DBAccess::Mgr_ module; All ORM/data mapping etc
     *  goes on inside this module. All data upgrade etc processes in this module. All DB IO in this module.
     *  WebServices::Model objects  (Devices etc) go in and out.
     * 
     *  \note not a singleton in of itself. Lifetime externally managed. But there exists at most one of them.
     * 
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
     */
    class Mgr {
    public:
        Mgr ();
        Mgr (const Mgr&) = delete;

    public:
        Mgr& operator= (const Mgr&) = delete;

    public:
        virtual ~Mgr ();

    public:
        /**
         *  Returns the ID of the device anchor holding exactly these hardware addresses, creating and storing one if none
         *  does. The lookup and the creation are one step, under the anchors' lock, so rollups computed concurrently get the
         *  same ID - one anchor per set of addresses.
         *
         *  With no hardware addresses, it returns a new ID and stores nothing.
         */
        nonvirtual GUID FindOrCreateDeviceID (const Set<String>& hwAddresses);

    public:
        /**
         *  Returns the network anchor with exactly this identity, creating and storing one if none has it. As
         *  FindOrCreateDeviceID, the lookup and the creation are one step, so rollups computed concurrently get the same
         *  anchor.
         */
        nonvirtual NetworkAnchor FindOrCreateNetworkAnchor (const NetworkIdentity& identity);

    public:
        /**
         *  As FindOrCreateNetworkAnchor, for a network interface
         */
        nonvirtual NetworkInterfaceAnchor FindOrCreateNetworkInterfaceAnchor (const NetworkInterfaceIdentity& identity);

    public:
        nonvirtual Mapping<GUID, DeviceAnchor> GetDeviceAnchors () const;

    public:
        nonvirtual Mapping<GUID, NetworkAnchor> GetNetworkAnchors () const;

    public:
        nonvirtual Mapping<GUID, NetworkInterfaceAnchor> GetNetworkInterfaceAnchors () const;

    public:
        nonvirtual Mapping<GUID, Device::UserOverridesType> GetDeviceUserSettings () const;

    public:
        nonvirtual optional<Device::UserOverridesType> LookupDevicesUserSettings (const GUID& guid) const;

    public:
        nonvirtual bool SetDeviceUserSettings (const GUID& id, const std::optional<Device::UserOverridesType>& settings);

    public:
        nonvirtual Mapping<GUID, Network::UserOverridesType> GetNetworkUserSettings () const;

    public:
        nonvirtual optional<Network::UserOverridesType> LookupNetworkUserSettings (const GUID& guid) const;

    public:
        // return true if changed
        nonvirtual bool SetNetworkUserSettings (const GUID& id, const std::optional<Network::UserOverridesType>& settings);

    public:
        /**
         *  Every event stored, by ID
         */
        nonvirtual Mapping<GUID, Event> GetEvents () const;

    public:
        /**
         *  Stores event, in place of any with its ID
         */
        nonvirtual void StoreEvent (const Event& event);

    public:
        nonvirtual void RemoveEvent (const GUID& id);

    public:
        /**
         *  This WTF instance's ID - the observer in its snapshots: made with its database, and kept in it
         */
        nonvirtual GUID GetInstanceID () const;

    public:
        /**
         *  This run's ID - made at each start of WTF
         */
        nonvirtual GUID GetRunID () const;

    public:
        /**
         *  Every snapshot stored, of every run - by snapshot ID
         */
        nonvirtual Mapping<GUID, NetworkInterfaceSnapshot> GetNetworkInterfaceSnapshots () const;

    public:
        /**
         *  As GetNetworkInterfaceSnapshots
         */
        nonvirtual Mapping<GUID, NetworkSnapshot> GetNetworkSnapshots () const;

    public:
        /**
         *  As GetNetworkInterfaceSnapshots
         */
        nonvirtual Mapping<GUID, DeviceSnapshot> GetDeviceSnapshots () const;

    public:
        /**
         *  Discovery's network interfaces now, each as its current snapshot - with that snapshot's ID, and Discovery's latest
         *  values. A change of key starts a new snapshot here, so the database thread, which stores the current snapshots
         *  every 30 s, may not have stored one yet.
         */
        nonvirtual Sequence<NetworkInterface> GetCurrentNetworkInterfaceSnapshots ();

    public:
        /**
         *  As GetCurrentNetworkInterfaceSnapshots, for networks: each names the current snapshots of its interfaces
         */
        nonvirtual Sequence<Network> GetCurrentNetworkSnapshots ();

    public:
        /**
         *  As GetCurrentNetworkInterfaceSnapshots, for devices: each names the current snapshots of its networks and interfaces
         */
        nonvirtual Sequence<Device> GetCurrentDeviceSnapshots ();

    public:
        /**
         *  The ID of the current snapshot of the device Discovery has with this ID - nullopt if it has none yet
         */
        nonvirtual optional<GUID> GetCurrentDeviceSnapshotID (const GUID& discoveryDeviceID) const;

    public:
        /**
         *  The ID Discovery has for the device whose current snapshot this is - nullopt for any other snapshot
         */
        nonvirtual optional<GUID> GetDiscoveryDeviceID (const GUID& deviceSnapshotID) const;

    public:
        /**
         *  The day documents of every measurement series measured on this day (UTC), as stored - this day's in progress, up to
         *  the last store (every 30 seconds)
         */
        nonvirtual Sequence<MeasurementDay> GetMeasurementDays (const Time::Date& day) const;

    public:
        /**
         *  How many days GetRoundTripAverages looks back, today included: two weeks, as in one there can be too few good hours
         *  to tell what is usual
         */
        static constexpr unsigned int kRoundTripAveragesDays{14};

    public:
        /**
         *  A probed series' intervals (Series::Kind's eGateway, eISP, eInternet, eDNS and eDevice) in which anything answered
         */
        struct RoundTripAverages {
            struct Interval {
                time_t       fStart{};   ///< seconds since 1970, UTC
                unsigned int fSeconds{}; ///< how long it was
                double       fAverage{}; ///< ms
            };
            MeasurementSeries  fSeries;
            Sequence<Interval> fIntervals;
        };

    public:
        /**
         *  Each probed series' interval averages stored in the last kRoundTripAveragesDays days (UTC) - to tell what is usual, to
         *  judge a round trip by. nullopt until the database thread first gathers them, a few minutes after WTF starts; then
         *  again every hour.
         */
        nonvirtual optional<Sequence<RoundTripAverages>> GetRoundTripAverages () const;

    public:
        /**
         *  Of GetMeasurementDays, for since and each day after it, the probed series this WTF agent measured (those of
         *  GetRoundTripAverages), with only their fTried, fAnswered and fAverage. Kept in memory, so quick: read from the
         *  database a few days at a time (today first) once WTF starts, and as stored from then on. \req since is at most
         *  kRoundTripAveragesDays - 1 days ago
         */
        nonvirtual Sequence<MeasurementDay> GetRoundTripDays (const Time::Date& since) const;

    public:
        /**
         *  The same of day alone, however long ago: one not in memory is read from the database, each time.
         */
        nonvirtual Sequence<MeasurementDay> GetRoundTripDay (const Time::Date& day) const;

    public:
        /**
         *  The settings stored - the defaults, if none are
         */
        nonvirtual Settings GetSettings () const;

    public:
        /**
         *  Stores settings, and hands Discovery the measurements' part
         *
         *  \req settings are valid (as WSImpl checks the API's)
         */
        nonvirtual void SetSettings (const Settings& settings);

    public:
        /**
         *  Throw if dbload/setup not yet completed.
         */
        virtual void CheckDatabaseLoadCompleted () = 0;

    public:
        nonvirtual uintmax_t GetDBFileSize () const;

    private:
        // stored with the rolled up device's ID as the document's ID, so a change replaces the record, and a removal finds it
        struct ExternalDeviceUserSettingsElt_ {
            GUID                      fDeviceID; // rolled up device id
            Device::UserOverridesType fUserSettings;
        };

    private:
        // as ExternalDeviceUserSettingsElt_
        struct ExternalNetworkUserSettingsElt_ {
            GUID                       fNetworkID; // rolled up network id
            Network::UserOverridesType fUserSettings;
        };

    private:
        // the one document of the Instance collection
        struct InstanceRecord_ {
            GUID     fID;
            DateTime fCreatedAt{DateTime::kMin};
        };

    private:
        // the one document of the Settings collection
        struct SettingsRecord_ {
            String   fID;
            Settings fSettings;
        };

    private:
        /*
         *  What identifies each kind of object - its key (Documentation/Design.md, "Step 2 in detail"): a change of key starts a
         *  new snapshot, but for one that only adds or loses what is not known (CombinedWith) - a gateway's hardware address
         *  ARP gives a moment later, an external address a lookup failed to get. The rest of an object is carried in its
         *  snapshot, taking the latest value.
         */
        struct NetworkInterfaceKey_ {
            IO::Network::Interface::SystemIDType fPlatformInterfaceID;
            optional<NetworkInterface::Type>     fType;
            optional<String>                     fHardwareAddress;
            String                               fFriendlyName;
            optional<String>                     fDescription;

            explicit NetworkInterfaceKey_ (const NetworkInterface& n);

            bool                           operator== (const NetworkInterfaceKey_&) const = default;
            optional<NetworkInterfaceKey_> CombinedWith (const NetworkInterfaceKey_& later) const; ///< as NetworkKey_'s
        };
        struct NetworkKey_ {
            Set<CIDR>                      fAddressRanges;
            Set<InternetAddress>           fGateways;
            Set<String>                    fGatewayHardwareAddresses;
            optional<Set<InternetAddress>> fExternalAddresses;
            Set<GUID>                      fInterfaces; ///< by Discovery's IDs, which last as long as the run

            explicit NetworkKey_ (const Network& n);

            bool operator== (const NetworkKey_&) const = default;
            /**
             *  The key of one snapshot seen with this key, then later: what either knows - nullopt unless each field is the
             *  same in both, or not known in one
             */
            optional<NetworkKey_> CombinedWith (const NetworkKey_& later) const;
        };
        struct DeviceKey_ {
            Set<String>          fHardwareAddresses;
            Set<InternetAddress> fInternetAddresses; ///< for a device with no hardware address; else empty

            explicit DeviceKey_ (const Device& d);

            bool                 operator== (const DeviceKey_&) const = default;
            optional<DeviceKey_> CombinedWith (const DeviceKey_& later) const; ///< the same, or one with no hardware address learning some
        };

    private:
        // the snapshot one of Discovery's objects is in now
        template <typename KEY>
        struct CurrentSnapshot_ {
            KEY      fKey;
            GUID     fID;
            DateTime fStartedAt; ///< DateTime::kMin for the object's first snapshot in the run: its seen ranges are not cut
        };

    private:
        // by Discovery's ID, the snapshot each of its objects is in now
        struct CurrentSnapshots_ {
            Mapping<GUID, CurrentSnapshot_<NetworkInterfaceKey_>> fNetworkInterfaces;
            Mapping<GUID, CurrentSnapshot_<NetworkKey_>>          fNetworks;
            Mapping<GUID, CurrentSnapshot_<DeviceKey_>>           fDevices;
        };

    private:
        // Discovery's objects now, as their current snapshots: networks name interfaces, and devices both, so asking for one
        // kind makes those before it current too, under the same lock
        enum class SnapshotKind_ {
            eNetworkInterfaces,
            eNetworks,
            eDevices
        };
        struct CurrentSnapshotObjects_ {
            Sequence<NetworkInterface> fNetworkInterfaces;
            Sequence<Network>          fNetworks;
            Sequence<Device>           fDevices;
        };
        nonvirtual CurrentSnapshotObjects_ GetCurrentSnapshots_ (SnapshotKind_ upTo);

    private:
        // the intervals Discovery measured since the last call, into their days
        nonvirtual void StoreMeasurements_ ();

    private:
        nonvirtual Mapping<String, MeasurementDay> ReadRoundTripDay_ (const Time::Date& day) const;

    private:
        // reads days not read yet into fRoundTripDays_ (two a call: a day's documents take a while to read); once all are
        // read, gathers the round-trip averages, then again each hour
        nonvirtual void UpdateRoundTripAverages_ ();

    private:
        /*
         *  Combined mapper for objects we write to the database. Contains all the objects mappers we need merged together,
         *  and any touchups on representation we need (like writing GUID as BLOB rather than string).
         */
        static const LazyInitialized<ObjectVariantMapper> kDBObjectMapper_;

    private:
        BackendApp::Common::DB fDB_; // Not accessed directly except during construction/destruction (connection pointers allocated in MGR CTOR)
        Execution::Thread::Ptr                                                         fDatabaseSyncThread_{};
        Synchronized<Mapping<GUID, DeviceAnchor>>                                      fCachedDeviceAnchors_;
        Synchronized<Mapping<GUID, NetworkAnchor>>                                     fCachedNetworkAnchors_;
        Synchronized<Mapping<GUID, NetworkInterfaceAnchor>>                            fCachedNetworkInterfaceAnchors_;
        Synchronized<Mapping<GUID, Device::UserOverridesType>>                         fCachedDeviceUserSettings_;
        Synchronized<Mapping<GUID, Network::UserOverridesType>>                        fCachedNetworkUserSettings_;
        Synchronized<Mapping<GUID, Event>>                                             fCachedEvents_;
        Synchronized<Document::ObjectCollection::Ptr<DeviceAnchor>>                    fDeviceAnchorsTableConnection_;
        Synchronized<Document::ObjectCollection::Ptr<NetworkAnchor>>                   fNetworkAnchorsTableConnection_;
        Synchronized<Document::ObjectCollection::Ptr<NetworkInterfaceAnchor>>          fNetworkInterfaceAnchorsTableConnection_;
        Synchronized<Document::ObjectCollection::Ptr<ExternalDeviceUserSettingsElt_>>  fDeviceUserSettingsTableConnection_;
        Synchronized<Document::ObjectCollection::Ptr<ExternalNetworkUserSettingsElt_>> fNetworkUserSettingsTableConnection_;
        Synchronized<Document::ObjectCollection::Ptr<Event>>                           fEventsTableConnection_;
        InstanceRecord_                                                                fInstance_; // set in the constructor, then constant
        const GUID                                                                     fRunID_{GUID::GenerateNew ()};
        Document::ObjectCollection::Ptr<DeviceSnapshot>  fDeviceSnapshotTableConnection_; // only accessed from a background database thread
        Document::ObjectCollection::Ptr<NetworkSnapshot> fNetworkSnapshotTableConnection_;                       // ''
        Document::ObjectCollection::Ptr<NetworkInterfaceSnapshot>     fNetworkInterfaceSnapshotTableConnection_; // ''
        Synchronized<Mapping<GUID, DeviceSnapshot>>                   fDBDeviceSnapshots_;           // mirror database contents in RAM
        Synchronized<Mapping<GUID, NetworkSnapshot>>                  fDBNetworkSnapshots_;          // ''
        Synchronized<Mapping<GUID, NetworkInterfaceSnapshot>>         fDBNetworkInterfaceSnapshots_; // ''
        Synchronized<CurrentSnapshots_>                               fCurrentSnapshots_;
        Synchronized<Document::ObjectCollection::Ptr<MeasurementDay>> fMeasurementDayTableConnection_;
        Mapping<String, MeasurementDay> fCurrentMeasurementDays_; // only accessed from the background database thread - today's, as stored
        Synchronized<Mapping<Time::Date, Mapping<String, MeasurementDay>>> fRoundTripDays_; // what GetRoundTripDays returns, by day and ID: each day once read
        optional<Time::TimePointSeconds>                               fRoundTripAveragesAt_; // '' - when last gathered
        Synchronized<optional<Sequence<RoundTripAverages>>>            fRoundTripAverages_;
        Synchronized<Document::ObjectCollection::Ptr<SettingsRecord_>> fSettingsTableConnection_;
        Synchronized<Settings>                                         fSettings_; // as stored (the defaults, if none is)

    protected:
        void _StartBackgroundThread ();

    private:
        void BackgroundDatabaseThread_ ();

    private:
        void BackupDB2_ (const filesystem::path& backupFile);

    protected:
        /*
         *  Called to load the database. Even if the database is not present (being created) - this will be called once
         *  and must succeed. Subclasses can override it to report back/know when database load is done.
         */
        virtual void _OneTimeStartupLoadDB ();
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "DBAccess.inl"

#endif /*_WhyTheFuckIsMyNetworkSoSlow_BackendApp_IntegratedModel_Private_DBAccess_h_*/
