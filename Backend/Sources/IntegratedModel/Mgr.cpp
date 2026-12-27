/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include "Stroika/Foundation/Common/GUID.h"
#include "Stroika/Foundation/Common/KeyValuePair.h"
#include "Stroika/Foundation/Containers/Association.h"
#include "Stroika/Foundation/Containers/KeyedCollection.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/DataExchange/ObjectVariantMapper.h"
#include "Stroika/Foundation/Debug/TimingTrace.h"
#include "Stroika/Foundation/Execution/Logger.h"
#include "Stroika/Foundation/Execution/Sleep.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Execution/Timeout.h"
#include "Stroika/Foundation/Math/Statistics.h"
#include "Stroika/Foundation/Time/Realtime.h"

#include "../Common/BLOBMgr.h"
#include "../Common/DB.h"

#include "../Discovery/Devices.h"
#include "../Discovery/Measurements.h"
#include "../Discovery/NetworkInterfaces.h"
#include "../Discovery/Networks.h"

#include "AppVersion.h"

#include "Private_/DBAccess.h"
#include "Private_/FromDiscovery.h"
#include "Private_/RolledUpDevices.h"
#include "Private_/RolledUpNetworkInterfaces.h"
#include "Private_/RolledUpNetworks.h"

#include "Mgr.h"

using namespace std;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Common;
using namespace Stroika::Foundation::Database;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Memory;
using namespace Stroika::Foundation::IO::Network;
using namespace Stroika::Foundation::IO::Network::HTTP;

using namespace WhyTheFuckIsMyNetworkSoSlow;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices;

using Stroika::Foundation::Common::GUID;
using Stroika::Foundation::Traversal::Iterable;
using Stroika::Foundation::Traversal::Range;

using WebServices::Model::Device;
using WebServices::Model::DeviceCollection;
using WebServices::Model::Network;
using WebServices::Model::NetworkAttachmentInfo;
using WebServices::Model::NetworkCollection;
using WebServices::Model::NetworkInterface;
using WebServices::Model::NetworkInterfaceCollection;
namespace History      = WebServices::Model::History;
namespace Measurements = WebServices::Model::Measurements;

namespace {
    struct MyDBAccessRep_ : IntegratedModel::Private_::DBAccess::Mgr {
        using inherited = IntegratedModel::Private_::DBAccess::Mgr;
        atomic<bool> fFinishedInitialDBLoad_{false};
        MyDBAccessRep_ ()
        {
            _StartBackgroundThread ();
        }
        virtual void CheckDatabaseLoadCompleted () override
        {
            if (not fFinishedInitialDBLoad_) {
                // Design Choice - could return non-standardized rollup IDs if DB not loaded, but then those IDs would
                // disappear later in the run, leading to possible client confusion. Best to just not say anything til DB loaded
                // Could ALSO do 2 stage DB load - critical stuff for IDs, and the detailed DB records. All we need is first
                // stage for here...
                static const auto kException_ = HTTP::Exception{HTTP::StatusCodes::kServiceUnavailable, "Database initialization not yet completed"_k};
                Execution::Throw (kException_);
            }
        }
        virtual void _OneTimeStartupLoadDB () override
        {
            Debug::TraceContextBumper ctx{"MyDBAccessRep_::_OneTimeStartupLoadDB"};
            Logger::sThe.Log (Logger::eInfo, "Opening database: '{}'"_f, BackendApp::Common::DB::fileName ());
            inherited::_OneTimeStartupLoadDB ();
            Logger::sThe.Log (Logger::eInfo, "Loaded {} network interface, {} network and {} device snapshots from database; this instance {}, this run {}"_f,
                              GetNetworkInterfaceSnapshots ().size (), GetNetworkSnapshots ().size (), GetDeviceSnapshots ().size (),
                              GetInstanceID (), GetRunID ());
            fFinishedInitialDBLoad_ = true;
        }
        bool GetFinishedInitialDBLoad () const
        {
            return fFinishedInitialDBLoad_;
        }
    };
    unique_ptr<MyDBAccessRep_> sDBAccessMgr_; // constructed on module activation
}

namespace {
    // a row of a rollup's history: o, with the observer and run of its stored snapshot - or this instance's and run's, for
    // one not stored yet (one of Discovery's objects now, before the database thread's next write)
    template <typename OBJECT>
    History::Row<OBJECT> MakeHistoryRow_ (const OBJECT& o, const Mapping<GUID, IntegratedModel::Private_::DBAccess::Snapshot<OBJECT>>& stored,
                                          const optional<Range<DateTime>>& when)
    {
        if (optional<IntegratedModel::Private_::DBAccess::Snapshot<OBJECT>> s = stored.Lookup (o.fID)) {
            return History::Row<OBJECT>{o, s->fObserver, s->fRun, when};
        }
        return History::Row<OBJECT>{o, sDBAccessMgr_->GetInstanceID (), sDBAccessMgr_->GetRunID (), when};
    }

    // most recently seen first; rows never seen last
    template <typename OBJECT>
    Sequence<History::Row<OBJECT>> MostRecentFirst_ (const Sequence<History::Row<OBJECT>>& rows)
    {
        return Sequence<History::Row<OBJECT>>{rows.OrderBy ([] (const History::Row<OBJECT>& l, const History::Row<OBJECT>& r) {
            return l.fWhen and (not r.fWhen or l.fWhen->GetUpperBound () > r.fWhen->GetUpperBound ());
        })};
    }
}

namespace {
    constexpr chrono::duration<double> kTTLForRollupsReturned_{10s};

    /**
     *  \brief RollupSummary_ - Data structures representing a rollups of various bits of networking/device etc data
     * 
     *  \note   These rollup objects are copyable.
     * 
     *  \note   Important design principle is that RolledUp... objects can be captured as of a point
     *          in time, and then additional data 'rolled in'.
     * 
     *          The reason this is important, is we have alot of historical data as a baseline (which is unchanging).
     *          And a small amount of data which is dynamic (e.g. current network readings). And we want to compute
     *          a summary of the past data with new data rolled in.
     * 
     *          We do most of the work up to a point in time (from the database). Save that snapshot. And then merge
     *          in additional data as needed.
     * 
     *  \note   The one thing that could cause us to have to COMPLETELY redo our computations, is when we change 'user settings'
     *          which control how the rollup happens.
     * 
     *  \note   Because each of these objects (e.g. Network and NetworkInterfaces) are separately rolled up, and separately cached,
     *          they CAN be out of date with respect to one another (@todo CONSIDER FIXING THIS BY PASSING IN ROLLUP TO USE
     *          AND QUICK CHECK IF SAME).
     */
    namespace RollupSummary_ {

        using IntegratedModel::Device;
        using IntegratedModel::Network;
        using IntegratedModel::NetworkAttachmentInfo;
        using IntegratedModel::NetworkInterface;

        using IntegratedModel::Private_::RolledUpDevices;
        using IntegratedModel::Private_::RolledUpNetworkInterfaces;
        using IntegratedModel::Private_::RolledUpNetworks;

    }

    /*
     *  The addresses of the devices the user watches, for Discovery's Measurements to probe: those each has now - in its
     *  current snapshot - not every one its rollup has seen, which another device may have now (DHCP)
     */
    Set<InternetAddress> WatchedDeviceAddresses_ ()
    {
        AssertNotNull (sDBAccessMgr_);
        auto      deviceRollups = RollupSummary_::RolledUpDevices::GetCached (sDBAccessMgr_.get ());
        Set<GUID> watched;
        for (const Device& d : deviceRollups.GetDevices ()) {
            if (d.fUserOverrides and d.fUserOverrides->fWatch.value_or (false)) {
                watched += d.fID;
            }
        }
        Set<InternetAddress> result;
        if (not watched.empty ()) {
            for (const Device& s : sDBAccessMgr_->GetCurrentDeviceSnapshots ()) {
                if (optional<GUID> rollupID = deviceRollups.MapAggregatedID2ItsRollupID (s.fID); rollupID and watched.Contains (*rollupID)) {
                    for (const auto& [networkID, attachment] : s.fAttachedNetworks) {
                        result += attachment.localAddresses;
                    }
                }
            }
        }
        return result;
    }

    /*
     *  This host's device - the machine WTF runs on - as rolled up: the rollup that merged in its current snapshot, under
     *  the snapshot's ID
     */
    optional<GUID> ThisHostRollupID_ (const RollupSummary_::RolledUpDevices& deviceRollups)
    {
        AssertNotNull (sDBAccessMgr_);
        optional<GUID> thisDeviceID = Discovery::DevicesMgr::sThe.GetThisDeviceID ();
        optional<GUID> snapshotID   = thisDeviceID ? sDBAccessMgr_->GetCurrentDeviceSnapshotID (*thisDeviceID) : nullopt;
        return snapshotID ? deviceRollups.MapAggregatedID2ItsRollupID (*snapshotID) : nullopt;
    }
}

/*
 ********************************************************************************
 ************************** IntegratedModel::Mgr::Activator *********************
 ********************************************************************************
 */
IntegratedModel::Mgr::Activator::Activator ()
{
    Debug::TraceContextBumper ctx{"IntegratedModel::Mgr::Activator::Activator"};
    Require (sDBAccessMgr_ == nullptr);
    sDBAccessMgr_ = make_unique<MyDBAccessRep_> ();
    Discovery::MeasurementsMgr::sThe.SetWatchedDeviceAddresses (WatchedDeviceAddresses_);
}

IntegratedModel::Mgr::Activator::~Activator ()
{
    Debug::TraceContextBumper ctx{"IntegratedModel::Mgr::Activator::~Activator"};
    Execution::Thread::SuppressInterruptionInContext suppressInterruption; // must complete this abort and wait for done - this cannot abort/throw
    Discovery::MeasurementsMgr::sThe.SetWatchedDeviceAddresses (nullptr); // first: it calls into what follows
    sDBAccessMgr_.reset ();
}

/*
 ********************************************************************************
 ****************************** IntegratedModel::Mgr ****************************
 ********************************************************************************
 */
Sequence<IntegratedModel::Device> IntegratedModel::Mgr::GetDevices () const
{
    Debug::TraceContextBumper ctx{Stroika_Foundation_Debug_OptionalizeTraceArgs ("IntegratedModel::Mgr::GetDevices")};
    Debug::TimingTrace        ttrc{"IntegratedModel::Mgr::GetDevices", .1s};
    AssertNotNull (sDBAccessMgr_);
    return Sequence<IntegratedModel::Device>{RollupSummary_::RolledUpDevices::GetCached (sDBAccessMgr_.get ()).GetDevices ()};
}

optional<IntegratedModel::Device> IntegratedModel::Mgr::GetDevice (const GUID& id, optional<Duration>* ttl) const
{
    AssertNotNull (sDBAccessMgr_);
    auto result = RollupSummary_::RolledUpDevices::GetCached (sDBAccessMgr_.get ()).GetDevices ().Lookup (id);
    if (result and ttl != nullptr) {
        Time::DurationSeconds timeSinceAppStarted = Time::clock_cast<Time::DisplayedRealtimeClock> (Time::GetTickCount ()).time_since_epoch ();
        bool justStarted = timeSinceAppStarted < 60s; // if just started, this trick of looking at EverSeen() doesn't work (cuz maybe just not discovered yet)
        auto everSeen = result->fSeen.EverSeen ();
        // This isn't a super-reliable way to check - find a better more reliable way to set the ttl
        if (not justStarted and everSeen and everSeen->GetUpperBound () + 15min < DateTime::Now ()) {
            *ttl = 2min;
        }
        else {
            *ttl = kTTLForRollupsReturned_;
        }
    }
    return result;
}

optional<Sequence<History::DeviceRow>> IntegratedModel::Mgr::GetDeviceHistory (const GUID& id) const
{
    AssertNotNull (sDBAccessMgr_);
    optional<Sequence<Device>> devices = RollupSummary_::RolledUpDevices::GetCached (sDBAccessMgr_.get ()).GetAggregatedDevices (id);
    if (not devices) {
        return nullopt;
    }
    Mapping<GUID, IntegratedModel::Private_::DBAccess::DeviceSnapshot> stored = sDBAccessMgr_->GetDeviceSnapshots ();
    return MostRecentFirst_ (
        devices->Map<Sequence<History::DeviceRow>> ([&] (const Device& d) { return MakeHistoryRow_ (d, stored, d.fSeen.EverSeen ()); }));
}

optional<GUID> IntegratedModel::Mgr::GetThisDeviceID () const
{
    AssertNotNull (sDBAccessMgr_);
    if (not sDBAccessMgr_->GetFinishedInitialDBLoad ()) {
        return nullopt; // no rollup IDs till then (CheckDatabaseLoadCompleted)
    }
    return ThisHostRollupID_ (RollupSummary_::RolledUpDevices::GetCached (sDBAccessMgr_.get ()));
}

std::optional<IntegratedModel::Device::UserOverridesType> IntegratedModel::Mgr::GetDeviceUserSettings (const GUID& id) const
{
    AssertNotNull (sDBAccessMgr_);
    return sDBAccessMgr_->LookupDevicesUserSettings (id);
}

void IntegratedModel::Mgr::SetDeviceUserSettings (const Common::GUID& id, const std::optional<IntegratedModel::Device::UserOverridesType>& settings)
{
    AssertNotNull (sDBAccessMgr_);
    if (sDBAccessMgr_->SetDeviceUserSettings (id, settings)) {
        RollupSummary_::RolledUpDevices::InvalidateCache ();
    }
}

std::optional<GUID> IntegratedModel::Mgr::GetCorrespondingDynamicDeviceID (const GUID& id) const
{
    AssertNotNull (sDBAccessMgr_);
    Set<GUID> dynamicDevices{Discovery::DevicesMgr::sThe.GetActiveDevices ().Map<Set<GUID>> ([] (const auto& d) { return d.fGUID; })};
    if (dynamicDevices.Contains (id)) {
        return id;
    }
    auto thisRolledUpDevice = RollupSummary_::RolledUpDevices::GetCached (sDBAccessMgr_.get ()).GetDevices ().Lookup (id);
    if (thisRolledUpDevice and thisRolledUpDevice->fAggregatesReversibly) {
        // then the dynamic device whose current snapshot this rollup aggregates
        for (const GUID& snapshotID : *thisRolledUpDevice->fAggregatesReversibly) {
            if (optional<GUID> d = sDBAccessMgr_->GetDiscoveryDeviceID (snapshotID); d and dynamicDevices.Contains (*d)) {
                return *d;
            }
        }
        DbgTrace ("Info: GetCorrespondingDynamicDeviceID found rollup device with no corresponding dynamic device (can happen if its a "
                  "historical device not on network right now)"_f);
    }
    return nullopt;
}

Sequence<IntegratedModel::Network> IntegratedModel::Mgr::GetNetworks () const
{
    Debug::TraceContextBumper ctx{Stroika_Foundation_Debug_OptionalizeTraceArgs ("IntegratedModel::Mgr::GetNetworks")};
    Debug::TimingTrace        ttrc{"IntegratedModel::Mgr::GetNetworks", 0.1s};
    AssertNotNull (sDBAccessMgr_);
    return Sequence<IntegratedModel::Network>{RollupSummary_::RolledUpNetworks::GetCached (sDBAccessMgr_.get ()).GetNetworks ()};
}

optional<IntegratedModel::Network> IntegratedModel::Mgr::GetNetwork (const GUID& id, optional<Duration>* ttl) const
{
    AssertNotNull (sDBAccessMgr_);
    auto networkRollupsCache = RollupSummary_::RolledUpNetworks::GetCached (sDBAccessMgr_.get ());
    // the ID of a network merged into another names that other
    auto result = networkRollupsCache.GetNetworks ().Lookup (networkRollupsCache.ResolveMergedID (id));
    if (result and ttl != nullptr) {
        *ttl = kTTLForRollupsReturned_;
    }
    return result;
}

optional<Sequence<History::NetworkRow>> IntegratedModel::Mgr::GetNetworkHistory (const GUID& id) const
{
    AssertNotNull (sDBAccessMgr_);
    optional<Sequence<Network>> networks = RollupSummary_::RolledUpNetworks::GetCached (sDBAccessMgr_.get ()).GetAggregatedNetworks (id);
    if (not networks) {
        return nullopt;
    }
    Mapping<GUID, IntegratedModel::Private_::DBAccess::NetworkSnapshot> stored = sDBAccessMgr_->GetNetworkSnapshots ();
    return MostRecentFirst_ (networks->Map<Sequence<History::NetworkRow>> (
        [&] (const Network& n) { return MakeHistoryRow_ (n, stored, n.fSeen.empty () ? optional<Range<DateTime>>{} : n.fSeen); }));
}

std::optional<IntegratedModel::Network::UserOverridesType> IntegratedModel::Mgr::GetNetworkUserSettings (const GUID& id) const
{
    AssertNotNull (sDBAccessMgr_);
    return sDBAccessMgr_->LookupNetworkUserSettings (id);
}

void IntegratedModel::Mgr::SetNetworkUserSettings (const Common::GUID& id, const std::optional<IntegratedModel::Network::UserOverridesType>& settings)
{
    AssertNotNull (sDBAccessMgr_);
    if (sDBAccessMgr_->SetNetworkUserSettings (id, settings)) {
        RollupSummary_::RolledUpNetworks::InvalidateCache ();
    }
}

Collection<IntegratedModel::NetworkInterface> IntegratedModel::Mgr::GetNetworkInterfaces () const
{
    // AS OF 2022-11-02 this returned the currently active network interfaces, but changed to mimic other accessors (rollups returned)
    Debug::TraceContextBumper ctx{Stroika_Foundation_Debug_OptionalizeTraceArgs ("IntegratedModel::Mgr::GetNetworkInterfaces")};
    Debug::TimingTrace        ttrc{"IntegratedModel::Mgr::GetNetworkInterfaces", 0.1s};
    AssertNotNull (sDBAccessMgr_);
    return Collection<IntegratedModel::NetworkInterface>{
        RollupSummary_::RolledUpNetworkInterfaces::GetCached (sDBAccessMgr_.get ()).GetNetworkInterfacess ()};
}

optional<IntegratedModel::NetworkInterface> IntegratedModel::Mgr::GetNetworkInterface (const GUID& id, optional<Duration>* ttl) const
{
    AssertNotNull (sDBAccessMgr_);
    auto result = RollupSummary_::RolledUpNetworkInterfaces::GetCached (sDBAccessMgr_.get ()).GetNetworkInterfacess ().Lookup (id);
    if (result) {
        if (ttl != nullptr) {
            *ttl = kTTLForRollupsReturned_;
        }
        auto deviceRollupCache = RollupSummary_::RolledUpDevices::GetCached (sDBAccessMgr_.get ());
        // could cache this info so dont need to search...
        if (auto i = deviceRollupCache.GetDevices ().First (
                [&id] (const Device& d) { return d.fAttachedNetworkInterfaces and d.fAttachedNetworkInterfaces->Contains (id); })) {
            result->fAttachedToDevices = Set<GUID>{i->fID};
        }
    }
    return result;
}

optional<Sequence<History::NetworkInterfaceRow>> IntegratedModel::Mgr::GetNetworkInterfaceHistory (const GUID& id) const
{
    AssertNotNull (sDBAccessMgr_);
    auto interfaceRollups = RollupSummary_::RolledUpNetworkInterfaces::GetCached (sDBAccessMgr_.get ());
    if (not interfaceRollups.GetNetworkInterfacess ().Lookup (id)) {
        return nullopt;
    }
    auto deviceRollups = RollupSummary_::RolledUpDevices::GetCached (sDBAccessMgr_.get ());
    Mapping<GUID, IntegratedModel::Private_::DBAccess::NetworkInterfaceSnapshot> stored = sDBAccessMgr_->GetNetworkInterfaceSnapshots ();
    Sequence<History::NetworkInterfaceRow>                                       result;
    for (NetworkInterface ni : interfaceRollups.GetRawNetworkInterfaces (interfaceRollups.GetConcreteIDsForRollup (id))) {
        // an interface has no seen of its own: it was seen when the devices it was on were
        optional<Range<DateTime>> when;
        Set<GUID>                 deviceRollupIDs;
        for (const GUID& deviceID : interfaceRollups.GetAttachedToDeviceIDs (ni.fID).value_or (Set<GUID>{})) {
            if (optional<GUID> rollupID = deviceRollups.MapAggregatedID2ItsRollupID (deviceID)) {
                deviceRollupIDs += *rollupID;
            }
            if (optional<Device> d = deviceRollups.GetAggregatedDevice (deviceID)) {
                if (optional<Range<DateTime>> seen = d->fSeen.EverSeen ()) {
                    when = when ? when->UnionBounds (*seen) : *seen;
                }
            }
        }
        ni.fAttachedToDevices = deviceRollupIDs.empty () ? optional<Set<GUID>>{} : deviceRollupIDs;
        result += MakeHistoryRow_ (ni, stored, when);
    }
    return MostRecentFirst_ (result);
}

Sequence<Measurements::Day> IntegratedModel::Mgr::GetMeasurementDays (const Time::Date& day) const
{
    AssertNotNull (sDBAccessMgr_);
    return sDBAccessMgr_->GetMeasurementDays (day);
}

namespace {
    using SeriesFilter_ = function<bool (const Measurements::Series&)>;

    /*
     *  Whether a series measures the device id names: probing it, at an address it has on the network the series was
     *  measured on - or, for this host's device, read from its OS, or its DNS lookups. nullopt if there is no such device.
     */
    optional<SeriesFilter_> DeviceSeriesFilter_ (const GUID& id)
    {
        AssertNotNull (sDBAccessMgr_);
        auto             deviceRollups = RollupSummary_::RolledUpDevices::GetCached (sDBAccessMgr_.get ());
        optional<Device> device        = deviceRollups.GetDevices ().Lookup (id);
        if (not device) {
            return nullopt;
        }
        auto networkRollups = RollupSummary_::RolledUpNetworks::GetCached (sDBAccessMgr_.get ());
        // what is read from the OS, and DNS lookups through it, are this host's: WTF stores only what it measured itself
        // (Documentation/Design.md, Peers)
        bool isThisHost = ThisHostRollupID_ (deviceRollups) == device->fID;
        return [=] (const Measurements::Series& s) {
            if (not s.fTarget) {
                return isThisHost;
            }
            optional<GUID>                  networkID  = networkRollups.FindMeasuredNetworkID (s);
            optional<NetworkAttachmentInfo> attachment = networkID ? device->fAttachedNetworks.Lookup (*networkID) : nullopt;
            return attachment and attachment->localAddresses.Contains (*s.fTarget);
        };
    }

    /*
     *  Whether a series was measured on the network id names (or a network merged into it). nullopt if there is no such
     *  network.
     */
    optional<SeriesFilter_> NetworkSeriesFilter_ (const GUID& id)
    {
        AssertNotNull (sDBAccessMgr_);
        auto networkRollups = RollupSummary_::RolledUpNetworks::GetCached (sDBAccessMgr_.get ());
        GUID networkID      = networkRollups.ResolveMergedID (id); // as GetNetwork
        if (not networkRollups.GetNetworks ().Lookup (networkID)) {
            return nullopt;
        }
        return [=] (const Measurements::Series& s) { return networkRollups.FindMeasuredNetworkID (s) == networkID; };
    }
}

optional<Sequence<Measurements::Day>> IntegratedModel::Mgr::GetDeviceMeasurementDays (const GUID& id, const Time::Date& day) const
{
    optional<SeriesFilter_> measures = DeviceSeriesFilter_ (id);
    if (not measures) {
        return nullopt;
    }
    return sDBAccessMgr_->GetMeasurementDays (day).Where ([&] (const Measurements::Day& d) { return (*measures) (d.fSeries); });
}

optional<Sequence<Measurements::Day>> IntegratedModel::Mgr::GetNetworkMeasurementDays (const GUID& id, const Time::Date& day) const
{
    optional<SeriesFilter_> measuredOn = NetworkSeriesFilter_ (id);
    if (not measuredOn) {
        return nullopt;
    }
    return sDBAccessMgr_->GetMeasurementDays (day).Where ([&] (const Measurements::Day& d) { return (*measuredOn) (d.fSeries); });
}

Sequence<Measurements::Recent> IntegratedModel::Mgr::GetRecentMeasurements () const
{
    return IntegratedModel::Private_::FromDiscovery::GetRecentMeasurements ();
}

optional<Sequence<Measurements::Recent>> IntegratedModel::Mgr::GetDeviceRecentMeasurements (const GUID& id) const
{
    optional<SeriesFilter_> measures = DeviceSeriesFilter_ (id);
    if (not measures) {
        return nullopt;
    }
    return GetRecentMeasurements ().Where ([&] (const Measurements::Recent& r) { return (*measures) (r.fSeries); });
}

optional<Sequence<Measurements::Recent>> IntegratedModel::Mgr::GetNetworkRecentMeasurements (const GUID& id) const
{
    optional<SeriesFilter_> measuredOn = NetworkSeriesFilter_ (id);
    if (not measuredOn) {
        return nullopt;
    }
    return GetRecentMeasurements ().Where ([&] (const Measurements::Recent& r) { return (*measuredOn) (r.fSeries); });
}

namespace {
    using HealthStatus_ = Measurements::Health::Status;
    using Probed_       = Measurements::Health::Probed;
    using Kind_         = Measurements::Series::Kind;

    // the probes "now" is judged from: the last three bursts, at the default interval (5 minutes)
    constexpr Time::DurationSeconds kHealthWindow_{15min};

    // the loss, %, at which a hop's status is Slow, then Bad
    constexpr double kSlowLossPercent_{10};
    constexpr double kBadLossPercent_{30};

    // ms: the round trip past which a hop is slow, then bad
    struct RoundTripLimits_ {
        double fSlowAbove;
        double fBadAbove;
    };

    // how long a hop must have been measured before it has a usual round trip: nights and evenings differ
    constexpr Time::DurationSeconds kUsualNeeds_{24h};

    // and before what it has been so far stands in for that
    constexpr Time::DurationSeconds kSoFarNeeds_{1h};

    // ms: the round trip that is bad on any network
    double BadOnAnyNetwork_ (Kind_ kind)
    {
        switch (kind) {
            case Kind_::eGateway:
                return 50;
            case Kind_::eISP:
                return 100;
            case Kind_::eInternet:
                return 150;
            case Kind_::eDNS:
                return 500; // the DNS server asks others, some far away
            default:
                return 200; // a watched device: often on Wi-Fi, often asleep
        }
    }

    /*
     *  Bad past what is bad on any network, and only there: one that answers every ping, if later than usual, still works.
     *  Lost pings are judged apart from this (Judged_).
     *
     *  Slow past twice the usual, and at least 20 ms more - a few ms of jitter on a fast link is not slow - or past what is bad
     *  on any network, however usual that is, so a link always that slow still shows.
     *
     *  With nothing to compare with, only what is bad on any network applies: no one number tells a slow link from one far
     *  from the public hosts, where 60 ms can be as good as it gets.
     *
     *  distance: ms of the round trip known not to be the link's doing. What is bad on any network is higher by as much.
     */
    RoundTripLimits_ RoundTripLimitsFrom_ (Kind_ kind, const optional<double>& usual, double distance)
    {
        double bad = BadOnAnyNetwork_ (kind) + distance;
        return {usual ? min (max (2 * *usual, *usual + 20), bad) : bad, bad};
    }

    /*
     *  What one hop, one public host or one watched device is judged by: the series of a kind - and probing one of these
     *  targets, where given.
     */
    struct SeriesOf_ {
        Kind_                          fKind{};
        optional<Set<InternetAddress>> fTargets{};

        bool Includes (const Measurements::Series& s) const
        {
            return s.fKind == fKind and (not fTargets or (s.fTarget and fTargets->Contains (*s.fTarget)));
        }
        bool operator== (const SeriesOf_&) const = default;
    };

    // One series' probes in the time judged
    struct Probes_ {
        Measurements::Series fSeries;
        unsigned int         fSent{};
        unsigned int         fAnswered{};
        Sequence<double>     fRoundTrips; // ms: of each probe answered - or, of a stored interval, their average
    };

    /*
     *  What is usual (Health::Probed's fUsual and fSoFar), from the averages stored: the round trip in the best quarter of the
     *  hours - the lower quartile of the hours' medians. So trouble does not become what is usual by lasting, unless it lasts
     *  for more than three quarters of the hours looked back on. It is taken by the hour so that a few quick answers in a bad
     *  hour do not count as a good one.
     *
     *  The first day's fSoFar is the same, of the few hours there are: of up to four, the best one. So the limits do not jump
     *  as fUsual takes over, and trouble that was there from the start shows once a better hour has been seen. One lucky hour
     *  does no harm on a fast link, as slow is at least 20 ms more (RoundTripLimitsFrom_).
     *
     *  Pooled, as the now is: one hop's series change their labels (the network's interfaces, as the OS reports them, come and
     *  go). Each is computed once, as judging a day asks for the same ones many times.
     *
     *  Only what was measured from one time (from) until another is looked at (UsualsOn_).
     */
    class Usuals_ {
    public:
        struct Usual {
            optional<double> fUsual;
            optional<double> fSoFar;
        };

        using RoundTripAverages = IntegratedModel::Private_::DBAccess::Mgr::RoundTripAverages;

        Usuals_ () = default;
        Usuals_ (const Sequence<RoundTripAverages>& past, time_t from, time_t until)
            : fPast_{past}
            , fFrom_{from}
            , fUntil_{until}
        {
        }

        Usual Get (const SeriesOf_& of)
        {
            if (auto i = ranges::find (fKnown_, of, &pair<SeriesOf_, Usual>::first); i != fKnown_.end ()) {
                return i->second;
            }
            map<time_t, vector<double>> averagesByHour; // by the hours since 1970
            // how long it was measured: a hop's targets are probed at the same times, so that is the longest any of them was
            map<optional<InternetAddress>, Time::DurationSeconds> measuredByTarget;
            Time::DurationSeconds                                 measured{};
            for (const RoundTripAverages& a : fPast_) {
                if (of.Includes (a.fSeries)) {
                    for (const RoundTripAverages::Interval& i : a.fIntervals) {
                        if (fFrom_ <= i.fStart and i.fStart < fUntil_) {
                            averagesByHour[i.fStart / kSecondsPerHour_].push_back (i.fAverage);
                            measured = max (measured, measuredByTarget[a.fSeries.fTarget] += Time::DurationSeconds{i.fSeconds});
                        }
                    }
                }
            }
            Usual result;
            if (measured >= kSoFarNeeds_) {
                vector<double> hours;
                for (const auto& [hour, averages] : averagesByHour) {
                    hours.push_back (Math::Median (averages));
                }
                (measured >= kUsualNeeds_ ? result.fUsual : result.fSoFar) = Math::Percentile (hours, 25);
            }
            fKnown_.emplace_back (of, result);
            return result;
        }

    private:
        static constexpr time_t kSecondsPerHour_{60 * 60};

        Sequence<RoundTripAverages>    fPast_;
        time_t                         fFrom_{};
        time_t                         fUntil_{};
        vector<pair<SeriesOf_, Usual>> fKnown_;
    };

    // What of is judged by: their probes together, and their usual
    Probed_ Figures_ (const SeriesOf_& of, const Iterable<Probes_>& probes, Usuals_* usuals)
    {
        RequireNotNull (usuals);
        Usuals_::Usual   usual = usuals->Get (of);
        Probed_          result{.fKind = of.fKind, .fUsual = usual.fUsual, .fSoFar = usual.fSoFar};
        Sequence<double> roundTrips;
        unsigned int     sent     = 0;
        unsigned int     answered = 0;
        for (const Probes_& p : probes) {
            if (of.Includes (p.fSeries)) {
                if (p.fSeries.fTarget) {
                    result.fTargets += *p.fSeries.fTarget;
                }
                sent += p.fSent;
                answered += p.fAnswered;
                roundTrips += p.fRoundTrips;
            }
        }
        if (sent != 0) {
            result.fRoundTrip   = roundTrips.Median ();
            result.fLossPercent = (sent - answered) * 100.0 / sent;
        }
        return result;
    }

    /*
     *  Those figures (Figures_), judged: their round trip, and the pings lost, each by itself; the status is the worse of the
     *  two. distance: as RoundTripLimitsFrom_'s.
     */
    Probed_ Judged_ (const Probed_& figures, double distance = 0)
    {
        Probed_          result = figures;
        RoundTripLimits_ limits = RoundTripLimitsFrom_ (figures.fKind, figures.fUsual ? figures.fUsual : figures.fSoFar, distance);
        result.fSlowAbove       = limits.fSlowAbove;
        result.fBadAbove        = limits.fBadAbove;
        if (not result.fLossPercent) {
            result.fStatus = HealthStatus_::eNone;
        }
        else if (not result.fRoundTrip) {
            result.fStatus = HealthStatus_::eDown;
        }
        else {
            auto trouble = [] (bool slow, bool bad) {
                return bad ? optional{HealthStatus_::eBad} : slow ? optional{HealthStatus_::eSlow} : nullopt;
            };
            result.fRoundTripTrouble = trouble (*result.fRoundTrip > limits.fSlowAbove, *result.fRoundTrip > limits.fBadAbove);
            result.fLossTrouble      = trouble (*result.fLossPercent >= kSlowLossPercent_, *result.fLossPercent >= kBadLossPercent_);
            result.fStatus           = max (result.fRoundTripTrouble, result.fLossTrouble).value_or (HealthStatus_::eNormal);
        }
        return result;
    }

    Set<InternetAddress> TargetsOf_ (Kind_ kind, const Iterable<Probes_>& probes)
    {
        Set<InternetAddress> result;
        for (const Probes_& p : probes) {
            if (p.fSeries.fKind == kind and p.fSeries.fTarget) {
                result += *p.fSeries.fTarget;
            }
        }
        return result;
    }

    /*
     *  The public hosts, each judged by itself, and the hop they make together. They share the way out, and so its troubles;
     *  but any one of them may be blocked here, be far from here, or have troubles of its own.
     *
     *  So the hop is slow, or bad, only if more than half of those answering are, and down only if none answers. Its figures
     *  are those of the hosts that make it so: the normal ones if it is normal, else the others. Its usual is known once each
     *  of theirs is: with only the others' in it, a host probed since lately would make it look slower than usual, or faster.
     *  And what is wrong with it is what is wrong with any of them, though no worse than its status.
     *
     *  And the round trip that is bad on any network is the nearest host's limit. Another host's is higher, by as much as it
     *  is further away.
     */
    struct PublicHosts_ {
        Probed_           fHop;
        Sequence<Probed_> fHosts;
    };
    PublicHosts_ JudgePublicHosts_ (const Iterable<Probes_>& probes, Usuals_* usuals)
    {
        auto figuresOf = [&] (const Set<InternetAddress>& hosts) { return Figures_ (SeriesOf_{Kind_::eInternet, hosts}, probes, usuals); };
        Set<InternetAddress> all = TargetsOf_ (Kind_::eInternet, probes);
        Sequence<Probed_>    figures;
        for (const InternetAddress& a : all) {
            figures += figuresOf (Set<InternetAddress>{a});
        }

        // What to expect of a host: its usual, once known. Until then its round trip now: a slow link delays every host alike, so
        // that still tells how much further away one is than another
        auto             expected = [] (const Probed_& h) { return h.fUsual ? h.fUsual : h.fSoFar ? h.fSoFar : h.fRoundTrip; };
        optional<double> nearest;
        for (const Probed_& h : figures) {
            if (optional<double> e = expected (h)) {
                nearest = min (nearest.value_or (*e), *e);
            }
        }
        auto judged = [&] (const Probed_& h) {
            optional<double> e = expected (h);
            return Judged_ (h, e ? *e - *nearest : 0);
        };

        PublicHosts_            result;
        Sequence<HealthStatus_> answering;
        for (const Probed_& h : figures) {
            result.fHosts += judged (h);
            if (h.fRoundTrip) {
                answering += result.fHosts.Last ()->fStatus;
            }
        }
        if (answering.empty ()) {
            result.fHop = judged (figuresOf (all));
            return result;
        }
        // best first: so more than half of them are as bad as this one, or worse
        HealthStatus_           status = answering.OrderBy (less<HealthStatus_>{}).Nth ((answering.size () - 1) / 2);
        Set<InternetAddress>    makeItSo;
        optional<HealthStatus_> roundTripTrouble; // the worst of theirs
        optional<HealthStatus_> lossTrouble;      // ''
        bool                    usualKnown = true;
        bool                    soFarKnown = true;
        for (const Probed_& h : result.fHosts) {
            if (h.fRoundTrip and (h.fStatus == HealthStatus_::eNormal) == (status == HealthStatus_::eNormal)) {
                makeItSo += h.fTargets;
                roundTripTrouble = max (roundTripTrouble, h.fRoundTripTrouble);
                lossTrouble      = max (lossTrouble, h.fLossTrouble);
                usualKnown       = usualKnown and h.fUsual;
                soFarKnown       = soFarKnown and (h.fUsual or h.fSoFar);
            }
        }
        Probed_ hop = figuresOf (makeItSo);
        if (not usualKnown) {
            optional<double> pooled = hop.fUsual ? hop.fUsual : hop.fSoFar;
            hop.fSoFar              = soFarKnown ? pooled : nullopt;
            hop.fUsual              = nullopt;
        }
        result.fHop                   = judged (hop);
        result.fHop.fStatus           = status;
        result.fHop.fRoundTripTrouble = min (roundTripTrouble, optional{status});
        result.fHop.fLossTrouble      = min (lossTrouble, optional{status});
        result.fHop.fTargets          = all;
        return result;
    }

    // The probes of one network, judged
    Measurements::Health JudgeHealth_ (const Iterable<Probes_>& probes, Usuals_* usuals)
    {
        Measurements::Health result;
        auto                 judgeKind   = [&] (Kind_ kind) { return Judged_ (Figures_ (SeriesOf_{kind}, probes, usuals)); };
        PublicHosts_         publicHosts = JudgePublicHosts_ (probes, usuals);
        result.fHops                     = {judgeKind (Kind_::eGateway), judgeKind (Kind_::eISP), publicHosts.fHop};
        result.fPublicHosts              = publicHosts.fHosts;
        /*
     *  Each hop as it bears on the traffic out: normal if a hop past it is, as a router can be slow to answer pings, or drop
     *  them, and still pass the traffic on well.
     *
     *  But not where its round trip is bad, unless something past it answers in under half that time. The limits of a hop
     *  further out are higher, so it can be normal with all of a bad Wi-Fi link's delay in its own round trip.
     */
        bool             normalPast = false;
        optional<double> soonestPast; // ms: the shortest round trip of the hops past this one, and of each public host
        for (const Probed_& h : result.fPublicHosts) {
            if (h.fRoundTrip) {
                soonestPast = min (soonestPast.value_or (*h.fRoundTrip), *h.fRoundTrip);
            }
        }
        for (size_t i = result.fHops.size (); i-- > 0;) {
            Measurements::Health::Probed h            = result.fHops[i];
            bool                         normal       = h.fStatus == HealthStatus_::eNormal;
            bool                         badRoundTrip = h.fRoundTripTrouble == HealthStatus_::eBad;
            bool                         soonerPast   = h.fRoundTrip and soonestPast and 2 * *soonestPast < *h.fRoundTrip;
            if (normalPast and h.fStatus != HealthStatus_::eNone and (not badRoundTrip or soonerPast)) {
                h.fStatus           = HealthStatus_::eNormal;
                h.fRoundTripTrouble = nullopt;
                h.fLossTrouble      = nullopt;
                result.fHops.SetAt (i, h);
            }
            normalPast = normalPast or normal;
            if (h.fRoundTrip) {
                soonestPast = min (soonestPast.value_or (*h.fRoundTrip), *h.fRoundTrip);
            }
        }
        // after them, as it is no hop: DNS working says nothing of the ISP's router or the public hosts, nor they of it
        result.fHops += judgeKind (Kind_::eDNS);
        // where the trouble starts: the nearest hop not normal - DNS only if every hop is
        if (result.fHops.All ([] (const Measurements::Health::Probed& h) { return h.fStatus == HealthStatus_::eNone; })) {
            result.fStatus = HealthStatus_::eNone;
        }
        else if (optional<Measurements::Health::Probed> first = result.fHops.First ([] (const Measurements::Health::Probed& h) {
                     return h.fStatus != HealthStatus_::eNone and h.fStatus != HealthStatus_::eNormal;
                 })) {
            result.fStatus    = first->fStatus;
            result.fTroubleAt = first->fKind;
        }
        else {
            result.fStatus = HealthStatus_::eNormal;
        }

        for (const InternetAddress& a : TargetsOf_ (Kind_::eDevice, probes)) {
            result.fWatchedDevices += Judged_ (Figures_ (SeriesOf_{Kind_::eDevice, Set<InternetAddress>{a}}, probes, usuals));
        }
        return result;
    }

    /*
     *  What is usual on a network, from the series measured on it - nullopt until that is known of any (GetRoundTripAverages).
     *
     *  An event can have it learned again from then on (Event::fLearnUsualAgain). So there is one from the start (0), and one
     *  from the time of each such event, each learned from what was measured until the next: the time before an event is still
     *  judged by what was usual before it.
     */
    optional<map<time_t, Usuals_>> UsualsOn_ (const GUID& network, const SeriesFilter_& measuredOn)
    {
        auto averages = sDBAccessMgr_->GetRoundTripAverages ();
        if (not averages) {
            return nullopt;
        }
        auto        ofNetwork = averages->Where ([&] (const Usuals_::RoundTripAverages& a) { return measuredOn (a.fSeries); });
        set<time_t> starts{0};
        for (const WebServices::Model::Event& e : IntegratedModel::Mgr::sThe.GetEvents (network)) {
            if (e.fLearnUsualAgain) {
                starts.insert (e.fWhen.As<time_t> ());
            }
        }
        map<time_t, Usuals_> result;
        time_t               until = numeric_limits<time_t>::max ();
        for (time_t from : starts | views::reverse) {
            result.emplace (from, Usuals_{ofNetwork, from, until});
            until = from;
        }
        return result;
    }

    // Of those, what was usual at this time
    Usuals_* UsualsAt_ (map<time_t, Usuals_>* usuals, time_t t)
    {
        return &prev (usuals->upper_bound (t))->second;
    }
}

void IntegratedModel::Mgr::NoteDeviceRescanned () const
{
    (void)Discovery::DevicesMgr::sThe.GetActiveDevices (0s); // refreshes what it caches
    RollupSummary_::RolledUpDevices::InvalidateCache ();
}

optional<Measurements::Health> IntegratedModel::Mgr::GetNetworkHealth (const GUID& id) const
{
    optional<SeriesFilter_> measuredOn = NetworkSeriesFilter_ (id);
    if (not measuredOn) {
        return nullopt;
    }
    DateTime          now = DateTime::NowUTC ();
    Sequence<Probes_> probes;
    for (const Measurements::Recent& r : GetRecentMeasurements ()) {
        if ((*measuredOn) (r.fSeries)) {
            Probes_ p{.fSeries = r.fSeries};
            double  windowStart = (now - kHealthWindow_ - r.fStart).count (); // seconds after r.fStart
            for (size_t i = 0; i < r.fSeconds.size (); ++i) {
                if (r.fSeconds[i] >= windowStart) {
                    ++p.fSent;
                    if (r.fValues[i]) {
                        ++p.fAnswered;
                        p.fRoundTrips += *r.fValues[i];
                    }
                }
            }
            probes += p;
        }
    }
    auto    usuals = UsualsOn_ (id, *measuredOn);
    Usuals_ notKnownYet;
    return JudgeHealth_ (probes, usuals ? UsualsAt_ (&*usuals, now.As<time_t> ()) : &notKnownYet);
}

optional<Sequence<Measurements::PastHealth>> IntegratedModel::Mgr::GetNetworkPastHealth (const GUID& id, const optional<Time::Date>& day) const
{
    optional<SeriesFilter_> measuredOn = NetworkSeriesFilter_ (id);
    if (not measuredOn) {
        return nullopt;
    }
    auto usuals = UsualsOn_ (id, *measuredOn);
    if (not usuals) {
        return Sequence<Measurements::PastHealth>{}; // only what is bad on any network would show
    }

    constexpr time_t kStep     = 15 * 60;
    constexpr time_t kDay      = 24 * 60 * 60;
    auto             dayStarts = [] (const Time::Date& d) { return DateTime{d, Time::TimeOfDay{0}, Time::Timezone::kUTC}.As<time_t> (); };
    time_t           now       = DateTime::NowUTC ().As<time_t> ();
    time_t           nowEnds   = now - now % kStep + kStep; // so the last one can still be in progress
    time_t           end       = day ? min (dayStarts (*day) + kDay, nowEnds) : nowEnds;
    time_t           oldest    = day ? dayStarts (*day) : nowEnds - kDay;

    // the days' columns as vectors, as each is read a little at a time, many times
    struct Day_ {
        Measurements::Series           fSeries;
        time_t                         fStart{};
        time_t                         fInterval{};
        vector<optional<unsigned int>> fTried;
        vector<optional<unsigned int>> fAnswered;
        vector<optional<double>>       fAverage;
    };
    vector<Day_> days;
    for (const Measurements::Day& d : day ? sDBAccessMgr_->GetRoundTripDay (*day) : sDBAccessMgr_->GetRoundTripDays (DateTime{oldest}.GetDate ())) {
        if ((*measuredOn) (d.fSeries)) {
            days.push_back (Day_{.fSeries   = d.fSeries,
                                 .fStart    = dayStarts (d.fDay),
                                 .fInterval = d.fIntervalSeconds,
                                 .fTried    = d.fTried.As<vector<optional<unsigned int>>> (),
                                 .fAnswered = d.fAnswered.As<vector<optional<unsigned int>>> (),
                                 .fAverage  = d.fAverage.As<vector<optional<double>>> ()});
        }
    }

    Sequence<Measurements::PastHealth> result;
    for (time_t start = oldest; start < end; start += kStep) {
        Sequence<Probes_> probes;
        for (const Day_& d : days) {
            // each interval any of which is in this quarter of an hour, as they can be longer (Settings)
            if (d.fInterval == 0 or start + kStep <= d.fStart) {
                continue;
            }
            Probes_ p{.fSeries = d.fSeries};
            for (size_t i = static_cast<size_t> (max<time_t> (start - d.fStart, 0) / d.fInterval);
                 i < d.fTried.size () and d.fStart + static_cast<time_t> (i) * d.fInterval < start + kStep; ++i) {
                p.fSent += d.fTried[i].value_or (0);
                p.fAnswered += i < d.fAnswered.size () ? d.fAnswered[i].value_or (0) : 0;
                if (i < d.fAverage.size () and d.fAverage[i]) {
                    p.fRoundTrips += *d.fAverage[i];
                }
            }
            if (p.fSent != 0) {
                probes += p;
            }
        }
        if (not probes.empty ()) {
            result += Measurements::PastHealth{JudgeHealth_ (probes, UsualsAt_ (&*usuals, start)),
                                               Range<DateTime>{DateTime{start}, DateTime{start + kStep}, Traversal::eClosedOpen}};
        }
    }
    return result;
}

Sequence<WebServices::Model::Event> IntegratedModel::Mgr::GetEvents (const optional<GUID>& network) const
{
    using WebServices::Model::Event;
    AssertNotNull (sDBAccessMgr_);
    auto            networks = RollupSummary_::RolledUpNetworks::GetCached (sDBAccessMgr_.get ());
    Sequence<Event> result;
    for (Event e : sDBAccessMgr_->GetEvents ().MappedValues ()) {
        if (e.fNetwork) {
            e.fNetwork = networks.ResolveMergedID (*e.fNetwork);
        }
        if (not network or not e.fNetwork or e.fNetwork == networks.ResolveMergedID (*network)) {
            result += e;
        }
    }
    return result.OrderBy ([] (const Event& l, const Event& r) { return l.fWhen < r.fWhen; });
}

void IntegratedModel::Mgr::StoreEvent (const WebServices::Model::Event& event)
{
    AssertNotNull (sDBAccessMgr_);
    sDBAccessMgr_->StoreEvent (event);
}

void IntegratedModel::Mgr::RemoveEvent (const Common::GUID& id)
{
    AssertNotNull (sDBAccessMgr_);
    sDBAccessMgr_->RemoveEvent (id);
}

WebServices::Model::Settings IntegratedModel::Mgr::GetSettings () const
{
    AssertNotNull (sDBAccessMgr_);
    return sDBAccessMgr_->GetSettings ();
}

void IntegratedModel::Mgr::SetSettings (const WebServices::Model::Settings& settings)
{
    AssertNotNull (sDBAccessMgr_);
    sDBAccessMgr_->SetSettings (settings);
}

uintmax_t IntegratedModel::Mgr::GetDBFileSize () const
{
    AssertNotNull (sDBAccessMgr_);
    return sDBAccessMgr_->GetDBFileSize ();
}