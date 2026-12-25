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

    // the loss, %, at which a hop is slow, then bad
    constexpr double kSlowLossPercent_{10};
    constexpr double kBadLossPercent_{30};

    // ms: the round trip past which a hop is slow, then bad
    struct RoundTripLimits_ {
        double fSlowAbove;
        double fBadAbove;
    };

    // how long a hop must have been measured before its median is its usual round trip: nights and evenings differ
    constexpr Time::DurationSeconds kUsualNeeds_{24h};

    // and before that median stands in for the usual, until there is one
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
     *  Slow past twice the usual, and at least 20 ms more - a few ms of jitter on a fast link is not slow; bad past four
     *  times it, and at least 80 ms more - but past what is bad on any network however usual that is, so a link always that
     *  slow still shows.
     *
     *  With nothing to compare with, only that last limit applies: no one number tells a slow link from one far from the
     *  public hosts, where 60 ms can be as good as it gets.
     *
     *  distance: ms of the round trip known not to be the link's doing. That last limit is higher by as much.
     */
    RoundTripLimits_ RoundTripLimitsFrom_ (Kind_ kind, const optional<double>& usual, double distance)
    {
        double badAnywhere = BadOnAnyNetwork_ (kind) + distance;
        if (not usual) {
            return {badAnywhere, badAnywhere};
        }
        double bad = min (max (4 * *usual, *usual + 80), badAnywhere);
        return {min (max (2 * *usual, *usual + 20), bad), bad};
    }

    using RoundTripAverages_ = IntegratedModel::Private_::DBAccess::Mgr::RoundTripAverages;

    /*
     *  What one hop, or one watched device - the series isOf picks - is judged by: their probes in the window before now
     *  together, and the usual from their averages in past. Pooled, as the now is: one hop's series change their labels (the
     *  network's interfaces, as the OS reports them, come and go).
     */
    Probed_ Figures_ (Kind_ kind, const SeriesFilter_& isOf, const Iterable<Measurements::Recent>& recent,
                      const Iterable<RoundTripAverages_>& past, const DateTime& now)
    {
        Probed_          result{.fKind = kind};
        Sequence<double> averages;
        // how long it was measured: a hop's targets are probed at the same times, so that is the longest any of them was
        map<optional<InternetAddress>, Time::DurationSeconds> measuredByTarget;
        Time::DurationSeconds                                 measured{};
        for (const RoundTripAverages_& a : past) {
            if (isOf (a.fSeries)) {
                averages += a.fValues;
                measured = max (measured, measuredByTarget[a.fSeries.fTarget] += Time::DurationSeconds{a.fSeconds});
            }
        }
        if (measured >= kUsualNeeds_) {
            result.fUsual = averages.Median ();
        }
        else if (measured >= kSoFarNeeds_) {
            result.fSoFar = averages.Median ();
        }

        Sequence<double> answered;
        unsigned int     sent = 0;
        for (const Measurements::Recent& r : recent) {
            if (not isOf (r.fSeries)) {
                continue;
            }
            if (r.fSeries.fTarget) {
                result.fTargets += *r.fSeries.fTarget;
            }
            double windowStart = (now - kHealthWindow_ - r.fStart).count (); // seconds after r.fStart
            for (size_t i = 0; i < r.fSeconds.size (); ++i) {
                if (r.fSeconds[i] >= windowStart) {
                    ++sent;
                    if (r.fValues[i]) {
                        answered += *r.fValues[i];
                    }
                }
            }
        }
        if (sent != 0) {
            result.fRoundTrip   = answered.Median ();
            result.fLossPercent = (sent - answered.size ()) * 100.0 / sent;
        }
        return result;
    }

    /*
     *  Those figures (Figures_), judged. distance: as RoundTripLimitsFrom_'s.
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
        else if (*result.fRoundTrip > limits.fBadAbove or *result.fLossPercent >= kBadLossPercent_) {
            result.fStatus = HealthStatus_::eBad;
        }
        else if (*result.fRoundTrip > limits.fSlowAbove or *result.fLossPercent >= kSlowLossPercent_) {
            result.fStatus = HealthStatus_::eSlow;
        }
        else {
            result.fStatus = HealthStatus_::eNormal;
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
     *
     *  And the round trip that is bad on any network is the nearest host's limit. Another host's is higher, by as much as it
     *  is further away.
     */
    struct PublicHosts_ {
        Probed_           fHop;
        Sequence<Probed_> fHosts;
    };
    PublicHosts_ JudgePublicHosts_ (const Iterable<Measurements::Recent>& recent, const Iterable<RoundTripAverages_>& past, const DateTime& now)
    {
        auto figuresOf = [&] (const Set<InternetAddress>& hosts) {
            return Figures_ (
                Kind_::eInternet,
                [&] (const Measurements::Series& s) { return s.fKind == Kind_::eInternet and s.fTarget and hosts.Contains (*s.fTarget); },
                recent, past, now);
        };
        Set<InternetAddress> all;
        for (const Measurements::Recent& r : recent) {
            if (r.fSeries.fKind == Kind_::eInternet and r.fSeries.fTarget) {
                all += *r.fSeries.fTarget;
            }
        }
        Sequence<Probed_> figures;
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
        HealthStatus_        status = answering.OrderBy (less<HealthStatus_>{}).Nth ((answering.size () - 1) / 2);
        Set<InternetAddress> makeItSo;
        bool                 usualKnown = true;
        bool                 soFarKnown = true;
        for (const Probed_& h : result.fHosts) {
            if (h.fRoundTrip and (h.fStatus == HealthStatus_::eNormal) == (status == HealthStatus_::eNormal)) {
                makeItSo += h.fTargets;
                usualKnown = usualKnown and h.fUsual;
                soFarKnown = soFarKnown and (h.fUsual or h.fSoFar);
            }
        }
        Probed_ hop = figuresOf (makeItSo);
        if (not usualKnown) {
            optional<double> pooled = hop.fUsual ? hop.fUsual : hop.fSoFar;
            hop.fSoFar              = soFarKnown ? pooled : nullopt;
            hop.fUsual              = nullopt;
        }
        result.fHop          = judged (hop);
        result.fHop.fStatus  = status;
        result.fHop.fTargets = all;
        return result;
    }
}

optional<Measurements::Health> IntegratedModel::Mgr::GetNetworkHealth (const GUID& id) const
{
    optional<SeriesFilter_> measuredOn = NetworkSeriesFilter_ (id);
    if (not measuredOn) {
        return nullopt;
    }
    Sequence<Measurements::Recent> recent =
        GetRecentMeasurements ().Where ([&] (const Measurements::Recent& r) { return (*measuredOn) (r.fSeries); });
    Sequence<RoundTripAverages_> past =
        sDBAccessMgr_->GetRoundTripAverages ().Where ([&] (const RoundTripAverages_& a) { return (*measuredOn) (a.fSeries); });
    DateTime             now = DateTime::NowUTC ();
    Measurements::Health result;
    auto                 judgeKind = [&] (Kind_ kind) {
        return Judged_ (Figures_ (kind, [kind] (const Measurements::Series& s) { return s.fKind == kind; }, recent, past, now));
    };
    PublicHosts_ publicHosts = JudgePublicHosts_ (recent, past, now);
    result.fHops             = {judgeKind (Kind_::eGateway), judgeKind (Kind_::eISP), publicHosts.fHop};
    result.fPublicHosts      = publicHosts.fHosts;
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
        bool                         badRoundTrip = h.fRoundTrip and *h.fRoundTrip > h.fBadAbove;
        bool                         soonerPast   = h.fRoundTrip and soonestPast and 2 * *soonestPast < *h.fRoundTrip;
        if (normalPast and h.fStatus != HealthStatus_::eNone and (not badRoundTrip or soonerPast)) {
            h.fStatus = HealthStatus_::eNormal;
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

    Set<InternetAddress> watched;
    for (const Measurements::Recent& r : recent) {
        if (r.fSeries.fKind == Kind_::eDevice and r.fSeries.fTarget) {
            watched += *r.fSeries.fTarget;
        }
    }
    for (const InternetAddress& a : watched) {
        result.fWatchedDevices += Judged_ (Figures_ (
            Kind_::eDevice, [&a] (const Measurements::Series& s) { return s.fKind == Kind_::eDevice and s.fTarget == a; }, recent, past, now));
    }
    return result;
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