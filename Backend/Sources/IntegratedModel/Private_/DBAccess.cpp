/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <algorithm>

#include "Stroika/Foundation/Common/GUID.h"
#include "Stroika/Foundation/Common/KeyValuePair.h"
#include "Stroika/Foundation/Containers/KeyedCollection.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/Cryptography/Digest/Algorithm/MD5.h"
#include "Stroika/Foundation/Cryptography/Digest/Digester.h"
#include "Stroika/Foundation/Cryptography/Format.h"
#include "Stroika/Foundation/DataExchange/ObjectVariantMapper.h"
#include "Stroika/Foundation/Database/Document/LocalDocumentDB.h"
#include "Stroika/Foundation/Database/Document/ObjectCollection.h"
#include "Stroika/Foundation/Debug/TimingTrace.h"
#include "Stroika/Foundation/Execution/Logger.h"

#include "../../Common/AppConfiguration.h"
#include "../../Common/BLOBMgr.h"
#include "../../Common/EthernetMACAddressOUIPrefixes.h"
#include "../../Discovery/Devices.h"
#include "../../Discovery/NetworkInterfaces.h"
#include "../../Discovery/Networks.h"

#include "FromDiscovery.h"

#include "DBAccess.h"

using namespace std;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Common;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::Database;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Memory;
using namespace Stroika::Foundation::IO::Network;
using namespace Stroika::Foundation::IO::Network::HTTP;
using namespace Stroika::Foundation::Traversal;

using namespace WhyTheFuckIsMyNetworkSoSlow;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices;

using Stroika::Foundation::Common::GUID;

using WebServices::Model::Device;
using WebServices::Model::Network;
using WebServices::Model::NetworkAttachmentInfo;
using WebServices::Model::NetworkInterface;

using IntegratedModel::Private_::DBAccess::DeviceAnchor;
using IntegratedModel::Private_::DBAccess::DeviceSnapshot;
using IntegratedModel::Private_::DBAccess::Event;
using IntegratedModel::Private_::DBAccess::InterfaceKind;
using IntegratedModel::Private_::DBAccess::MeasurementDay;
using IntegratedModel::Private_::DBAccess::MeasurementSeries;
using IntegratedModel::Private_::DBAccess::Mgr;
using IntegratedModel::Private_::DBAccess::NetworkAnchor;
using IntegratedModel::Private_::DBAccess::NetworkIdentity;
using IntegratedModel::Private_::DBAccess::NetworkInterfaceAnchor;
using IntegratedModel::Private_::DBAccess::NetworkInterfaceIdentity;
using IntegratedModel::Private_::DBAccess::NetworkInterfaceSnapshot;
using IntegratedModel::Private_::DBAccess::NetworkSnapshot;
using IntegratedModel::Private_::DBAccess::Settings;

/*
 ********************************************************************************
 ************** IntegratedModel::Private_::DBAccess::GetInterfaceKind ***********
 ********************************************************************************
 */
optional<InterfaceKind> IntegratedModel::Private_::DBAccess::GetInterfaceKind (const NetworkInterface& n)
{
    using Type = NetworkInterface::Type;
    if (n.fType == Type::eLoopback) {
        return InterfaceKind::eLoopback;
    }
    if (n.fHostInternal == true) {
        return InterfaceKind::eHostInternal;
    }
    if (not n.fType) {
        return nullopt;
    }
    switch (*n.fType) {
        case Type::eEthernet:
            return InterfaceKind::eEthernet;
        case Type::eWiFi:
            return InterfaceKind::eWiFi;
        case Type::ePPP:
        case Type::eTunnel:
            return InterfaceKind::eTunnel;
        default:
            return InterfaceKind::eOther;
    }
}

/*
 ********************************************************************************
 ************** IntegratedModel::Private_::DBAccess::NetworkIdentity ************
 ********************************************************************************
 */
NetworkIdentity& NetworkIdentity::operator+= (const NetworkIdentity& rhs)
{
    fAddressRanges += rhs.fAddressRanges;
    fGateways += rhs.fGateways;
    fGatewayHardwareAddresses += rhs.fGatewayHardwareAddresses;
    fExternalAddresses += rhs.fExternalAddresses;
    fInterfaces += rhs.fInterfaces;
    fInterfaceTypes += rhs.fInterfaceTypes;
    return *this;
}

/*
 ********************************************************************************
 ********* IntegratedModel::Private_::DBAccess::NetworkInterfaceIdentity ********
 ********************************************************************************
 */
NetworkInterfaceIdentity& NetworkInterfaceIdentity::operator+= (const NetworkInterfaceIdentity& rhs)
{
    if (fPlatformInterfaceID.empty ()) {
        fPlatformInterfaceID = rhs.fPlatformInterfaceID;
    }
    if (not fType) {
        fType = rhs.fType;
    }
    if (not fBurnedInHardwareAddress) {
        fBurnedInHardwareAddress = rhs.fBurnedInHardwareAddress;
    }
    if (not fHostInternalName) {
        fHostInternalName = rhs.fHostInternalName;
    }
    return *this;
}

/*
 ********************************************************************************
 ******************* IntegratedModel::Private_::DBAccess - measurements **********
 ********************************************************************************
 */
namespace {
    // the ID of the Settings collection's one document
    const String kSettingsID_{"settings"sv};

    Discovery::MeasurementOptions ToDiscovery_ (const Model::Settings::Measurements& m)
    {
        return Discovery::MeasurementOptions{
            .fGateways             = m.fGateways,
            .fISP                  = m.fISP,
            .fInternet             = m.fInternet,
            .fDNS                  = m.fDNS,
            .fWiFi                 = m.fWiFi,
            .fTraffic              = m.fTraffic,
            .fWatchedDevices       = m.fWatchedDevices,
            .fAutomaticPublicHosts = m.fAutomaticPublicHosts,
            .fPublicHosts          = m.fPublicHosts,
            .fInterval             = chrono::minutes{m.fIntervalMinutes},
            .fProbesPerBurst       = m.fProbesPerBurst,
            .fProbeSpacing         = Time::DurationSeconds{m.fProbeSpacingSeconds},
            .fProbeTimeout         = Time::DurationSeconds{m.fProbeTimeoutSeconds},
            .fSampleInterval       = chrono::seconds{m.fSampleSeconds},
        };
    }

    // a day document's ID: a hash of its series, observer included, then the day, then the interval's length (seconds)
    String MakeMeasurementDayID_ (const GUID& observer, const Discovery::MeasurementSeries& series, const Time::Date& day, chrono::seconds interval)
    {
        string label = (observer.As<String> () + ";"sv + series.GetCanonicalText ()).AsUTF8<string> ();
        String hash =
            Cryptography::Format<String> (Cryptography::Digest::ComputeDigest<Cryptography::Digest::Algorithm::MD5> (as_bytes (span{label})));
        chrono::year_month_day ymd = day.As<chrono::year_month_day> ();
        return "{}-{:04}{:02}{:02}-{}"_f(hash, static_cast<int> (ymd.year ()), static_cast<unsigned int> (ymd.month ()),
                                         static_cast<unsigned int> (ymd.day ()), interval.count ());
    }

    // \req interval.fStart is on d's day
    void SetInterval_ (MeasurementDay* d, const Discovery::MeasurementInterval& interval)
    {
        RequireNotNull (d);
        Require (interval.fStart.GetDate () == d->fDay);
        Require (d->fIntervalSeconds != 0);
        size_t slot  = static_cast<size_t> (interval.fStart.As<time_t> () % (24 * 60 * 60) / d->fIntervalSeconds);
        auto   setAt = [slot] (auto& column, const auto& value) {
            while (column.size () <= slot) {
                column.Append (nullopt);
            }
            column.SetAt (slot, value);
        };
        setAt (d->fTried, interval.fTried);
        setAt (d->fAnswered, interval.fAnswered);
        setAt (d->fMin, interval.fMin);
        setAt (d->fAverage, interval.fAverage);
        setAt (d->fMax, interval.fMax);
        setAt (d->fP95, interval.fP95);
        setAt (d->fJitter, interval.fJitter);
    }

    // a time the health of a network is judged by (Mgr::GetNetworkHealth) - a round trip, or a DNS lookup - not read from the OS
    bool IsRoundTrip_ (MeasurementSeries::Kind kind)
    {
        using Kind = MeasurementSeries::Kind;
        return kind == Kind::eGateway or kind == Kind::eISP or kind == Kind::eInternet or kind == Kind::eDevice or kind == Kind::eDNS;
    }

    // d as Mgr::GetRoundTripDays returns it
    MeasurementDay AsRoundTripDay_ (const MeasurementDay& d)
    {
        return MeasurementDay{.fID              = d.fID,
                              .fObserver        = d.fObserver,
                              .fSeries          = d.fSeries,
                              .fDay             = d.fDay,
                              .fIntervalSeconds = d.fIntervalSeconds,
                              .fTried           = d.fTried,
                              .fAnswered        = d.fAnswered,
                              .fAverage         = d.fAverage};
    }
}

/*
 ********************************************************************************
 ****************** IntegratedModel::Private_::DBAccess::Mgr ********************
 ********************************************************************************
 */
const LazyInitialized<ObjectVariantMapper> Mgr::kDBObjectMapper_{[] () {
    ObjectVariantMapper mapper;

    mapper += NetworkInterface::kMapper;
    mapper += Network::kMapper;
    mapper += Device::kMapper;

    // lower-camel-case names happier in javascript? Its openness written only where not fully closed (none are)
    mapper.AddCommonType<Range<DateTime>> (ObjectVariantMapper::RangeSerializerOptions{
        .fLowerBoundFieldName = "lowerBound"sv, .fUpperBoundFieldName = "upperBound"sv, .fDefaultOpenness = Traversal::RangeOpenness::eFullyClosed});

    // Document::kID ("id") names each record's document, so AddOrUpdate replaces it, and Remove finds it
    mapper.AddClass<DeviceAnchor> ({
        {Document::kID, &DeviceAnchor::fID},
        {"hardwareAddresses"sv, &DeviceAnchor::fHardwareAddresses},
    });
    mapper.AddCommonType<InterfaceKind> ();
    mapper.AddCommonType<Set<InterfaceKind>> ();
    mapper.AddClass<NetworkIdentity> ({
        {"addressRanges"sv, &NetworkIdentity::fAddressRanges},
        {"gateways"sv, &NetworkIdentity::fGateways},
        {"gatewayHardwareAddresses"sv, &NetworkIdentity::fGatewayHardwareAddresses},
        {"externalAddresses"sv, &NetworkIdentity::fExternalAddresses},
        {"interfaces"sv, &NetworkIdentity::fInterfaces},
        {"interfaceTypes"sv, &NetworkIdentity::fInterfaceTypes},
    });
    mapper.AddClass<NetworkAnchor> ({
        {Document::kID, &NetworkAnchor::fID},
        {"identity"sv, &NetworkAnchor::fIdentity},
        {"createdAt"sv, &NetworkAnchor::fCreatedAt},
    });
    mapper.AddCommonType<optional<InterfaceKind>> ();
    mapper.AddCommonType<optional<String>> ();
    mapper.AddClass<NetworkInterfaceIdentity> ({
        {"platformInterfaceID"sv, &NetworkInterfaceIdentity::fPlatformInterfaceID},
        {"type"sv, &NetworkInterfaceIdentity::fType},
        {"burnedInHardwareAddress"sv, &NetworkInterfaceIdentity::fBurnedInHardwareAddress},
        {"hostInternalName"sv, &NetworkInterfaceIdentity::fHostInternalName},
    });
    mapper.AddClass<NetworkInterfaceAnchor> ({
        {Document::kID, &NetworkInterfaceAnchor::fID},
        {"identity"sv, &NetworkInterfaceAnchor::fIdentity},
        {"createdAt"sv, &NetworkInterfaceAnchor::fCreatedAt},
    });
    // a snapshot is stored as its object, with its observer and run beside the object's fields
    mapper.AddSubClass<DeviceSnapshot, Device> ({
        {"observer"sv, &DeviceSnapshot::fObserver},
        {"run"sv, &DeviceSnapshot::fRun},
    });
    mapper.AddSubClass<NetworkSnapshot, Network> ({
        {"observer"sv, &NetworkSnapshot::fObserver},
        {"run"sv, &NetworkSnapshot::fRun},
    });
    mapper.AddSubClass<NetworkInterfaceSnapshot, NetworkInterface> ({
        {"observer"sv, &NetworkInterfaceSnapshot::fObserver},
        {"run"sv, &NetworkInterfaceSnapshot::fRun},
    });
    mapper.AddClass<InstanceRecord_> ({
        {Document::kID, &InstanceRecord_::fID},
        {"createdAt"sv, &InstanceRecord_::fCreatedAt},
    });
    mapper.AddClass<ExternalDeviceUserSettingsElt_> ({
        {"UserSettings"sv, &ExternalDeviceUserSettingsElt_::fUserSettings},
        {Document::kID, &ExternalDeviceUserSettingsElt_::fDeviceID},
    });
    mapper.AddClass<ExternalNetworkUserSettingsElt_> ({
        {"UserSettings"sv, &ExternalNetworkUserSettingsElt_::fUserSettings},
        {Document::kID, &ExternalNetworkUserSettingsElt_::fNetworkID},
    });
    mapper += Model::Measurements::kMapper;
    mapper += Model::Event::kMapper;
    mapper += Model::Settings::kMapper;
    mapper.AddClass<SettingsRecord_> ({
        {Document::kID, &SettingsRecord_::fID},
        {"settings"sv, &SettingsRecord_::fSettings},
    });

    return mapper;
}};

Mgr::Mgr ()
{
    Debug::TraceContextBumper ctx{"IntegratedModel::{}::Mgr_::CTOR"};

    auto conn = fDB_.GetInternallySynchronizedConnection (); // a single shared connection-ptr to DB (internally synchronized)

    fDeviceAnchorsTableConnection_ = Document::ObjectCollection::New<DeviceAnchor> (conn.CreateCollection ("DeviceAnchors"sv), kDBObjectMapper_);
    fNetworkAnchorsTableConnection_ = Document::ObjectCollection::New<NetworkAnchor> (conn.CreateCollection ("NetworkAnchors"sv), kDBObjectMapper_);
    fNetworkInterfaceAnchorsTableConnection_ =
        Document::ObjectCollection::New<NetworkInterfaceAnchor> (conn.CreateCollection ("NetworkInterfaceAnchors"sv), kDBObjectMapper_);
    fDeviceUserSettingsTableConnection_ =
        Document::ObjectCollection::New<ExternalDeviceUserSettingsElt_> (conn.CreateCollection ("DeviceUserSettings"sv), kDBObjectMapper_);
    fNetworkUserSettingsTableConnection_ =
        Document::ObjectCollection::New<ExternalNetworkUserSettingsElt_> (conn.CreateCollection ("NetworkUserSettings"sv), kDBObjectMapper_);
    fEventsTableConnection_ = Document::ObjectCollection::New<Event> (conn.CreateCollection ("Events"sv), kDBObjectMapper_);
    fDeviceSnapshotTableConnection_ = Document::ObjectCollection::New<DeviceSnapshot> (conn.CreateCollection ("DeviceSnapshots"sv), kDBObjectMapper_);
    fNetworkSnapshotTableConnection_ = Document::ObjectCollection::New<NetworkSnapshot> (conn.CreateCollection ("NetworkSnapshots"sv), kDBObjectMapper_);
    fNetworkInterfaceSnapshotTableConnection_ =
        Document::ObjectCollection::New<NetworkInterfaceSnapshot> (conn.CreateCollection ("NetworkInterfaceSnapshots"sv), kDBObjectMapper_);
    fMeasurementDayTableConnection_ = Document::ObjectCollection::New<MeasurementDay> (conn.CreateCollection ("MeasurementDays"sv), kDBObjectMapper_);

    try {
        auto instance = Document::ObjectCollection::New<InstanceRecord_> (conn.CreateCollection ("Instance"sv), kDBObjectMapper_);
        if (optional<InstanceRecord_> i = instance.GetAll ().First ()) {
            fInstance_ = *i;
        }
        else {
            fInstance_ = InstanceRecord_{.fID = GUID::GenerateNew (), .fCreatedAt = DateTime::Now ()};
            instance.AddOrUpdate (fInstance_);
        }
    }
    catch (...) {
        Logger::sThe.Log (Logger::eCriticalError, "Failed to load or make this instance's ID in the db: {}"_f, current_exception ());
        Execution::ReThrow ();
    }

    // settings that cannot be read, or used, are not fatal: WTF then runs with the defaults
    fSettingsTableConnection_ = Document::ObjectCollection::New<SettingsRecord_> (conn.CreateCollection ("Settings"sv), kDBObjectMapper_);
    try {
        if (optional<SettingsRecord_> s = fSettingsTableConnection_.rwget ().cref ().Get (kSettingsID_)) {
            if (optional<String> problem = s->fSettings.FindProblem ()) {
                Logger::sThe.Log (Logger::eWarning, "Ignoring the settings stored in the database, and using the defaults: {}"_f, *problem);
            }
            else {
                fSettings_.store (s->fSettings);
            }
        }
    }
    catch (...) {
        Logger::sThe.Log (Logger::eWarning, "Failed to load the settings from the database (using the defaults): {}"_f, current_exception ());
    }
    Discovery::MeasurementsMgr::sThe.SetOptions (ToDiscovery_ (fSettings_.load ().fMeasurements));

    // Each table is read before its cache is locked: everywhere else the cache's lock is taken first, then the table's
    try {
        Debug::TimingTrace ttrc{"...load of fCachedDeviceAnchors_ from database ", 1s};
        auto               anchors = fDeviceAnchorsTableConnection_.rwget ().cref ().GetAll ().Map<Mapping<GUID, DeviceAnchor>> (
            [] (const DeviceAnchor& i) { return KeyValuePair<GUID, DeviceAnchor>{i.fID, i}; });
        fCachedDeviceAnchors_.store (move (anchors));
    }
    catch (...) {
        Logger::sThe.Log (Logger::eCriticalError, "Failed to load fCachedDeviceAnchors_ from db: {}"_f, current_exception ());
        Execution::ReThrow ();
    }
    try {
        Debug::TimingTrace ttrc{"...load of fCachedNetworkAnchors_ from database ", 1s};
        auto               anchors = fNetworkAnchorsTableConnection_.rwget ().cref ().GetAll ().Map<Mapping<GUID, NetworkAnchor>> (
            [] (const NetworkAnchor& i) { return KeyValuePair<GUID, NetworkAnchor>{i.fID, i}; });
        fCachedNetworkAnchors_.store (move (anchors));
    }
    catch (...) {
        Logger::sThe.Log (Logger::eCriticalError, "Failed to load fCachedNetworkAnchors_ from db: {}"_f, current_exception ());
        Execution::ReThrow ();
    }
    try {
        Debug::TimingTrace ttrc{"...load of fCachedNetworkInterfaceAnchors_ from database ", 1s};
        auto anchors = fNetworkInterfaceAnchorsTableConnection_.rwget ().cref ().GetAll ().Map<Mapping<GUID, NetworkInterfaceAnchor>> (
            [] (const NetworkInterfaceAnchor& i) { return KeyValuePair<GUID, NetworkInterfaceAnchor>{i.fID, i}; });
        fCachedNetworkInterfaceAnchors_.store (move (anchors));
    }
    catch (...) {
        Logger::sThe.Log (Logger::eCriticalError, "Failed to load fCachedNetworkInterfaceAnchors_ from db: {}"_f, current_exception ());
        Execution::ReThrow ();
    }
    try {
        Debug::TimingTrace ttrc{"...load of fCachedDeviceUserSettings_ from database ", 1s};
        auto userSettings = fDeviceUserSettingsTableConnection_.rwget ().cref ().GetAll ().Map<Mapping<GUID, Model::Device::UserOverridesType>> (
            [] (const auto& i) { return KeyValuePair<GUID, Model::Device::UserOverridesType>{i.fDeviceID, i.fUserSettings}; });
        fCachedDeviceUserSettings_.store (move (userSettings));
    }
    catch (...) {
        Logger::sThe.Log (Logger::eCriticalError, "Failed to load fCachedDeviceUserSettings_ from db: {}"_f, current_exception ());
        Execution::ReThrow ();
    }
    try {
        Debug::TimingTrace ttrc{"...load of fCachedNetworkUserSettings_ from database ", 1s};
        auto userSettings = fNetworkUserSettingsTableConnection_.rwget ().cref ().GetAll ().Map<Mapping<GUID, Model::Network::UserOverridesType>> (
            [] (const auto& i) { return KeyValuePair<GUID, Model::Network::UserOverridesType>{i.fNetworkID, i.fUserSettings}; });
        fCachedNetworkUserSettings_.store (move (userSettings));
    }
    catch (...) {
        Logger::sThe.Log (Logger::eCriticalError, "Failed to load fCachedNetworkUserSettings_ from db: {}"_f, current_exception ());
        Execution::ReThrow ();
    }
    try {
        auto events = fEventsTableConnection_.rwget ().cref ().GetAll ().Map<Mapping<GUID, Event>> (
            [] (const Event& i) { return KeyValuePair<GUID, Event>{i.fID, i}; });
        fCachedEvents_.store (move (events));
    }
    catch (...) {
        Logger::sThe.Log (Logger::eCriticalError, "Failed to load fCachedEvents_ from db: {}"_f, current_exception ());
        Execution::ReThrow ();
    }
}

Mgr::~Mgr ()
{
    Debug::TraceContextBumper ctx{"IntegratedModel::{}::Mgr::DTOR"};
    Execution::Thread::SuppressInterruptionInContext suppressInterruption; // must complete this abort and wait for done - this cannot abort/throw
    fDatabaseSyncThread_.AbortAndWaitForDone ();
}

GUID Mgr::FindOrCreateDeviceID (const Set<String>& hwAddresses)
{
    if (hwAddresses.empty ()) {
        WeakAssert (false);
        return GUID::GenerateNew ();
    }
    auto lk = fCachedDeviceAnchors_.rwget ();
    for (const DeviceAnchor& i : lk.cref ().MappedValues ()) {
        if (i.fHardwareAddresses == hwAddresses) {
            return i.fID;
        }
    }
    DeviceAnchor newAnchor{.fID = GUID::GenerateNew (), .fHardwareAddresses = hwAddresses};
    fDeviceAnchorsTableConnection_.rwget ().cref ().AddOrUpdate (newAnchor);
    lk.rwref ().Add (newAnchor.fID, newAnchor);
    return newAnchor.fID;
}

NetworkAnchor Mgr::FindOrCreateNetworkAnchor (const NetworkIdentity& identity)
{
    Debug::TimingTrace ttrc{"FindOrCreateNetworkAnchor", 1ms}; // sb very quick
    auto               lk = fCachedNetworkAnchors_.rwget ();
    if (auto i = lk.cref ().MappedValues ().First ([&] (const NetworkAnchor& a) { return a.fIdentity == identity; })) {
        return *i;
    }
    NetworkAnchor newAnchor{.fID = GUID::GenerateNew (), .fIdentity = identity, .fCreatedAt = DateTime::Now ()};
    fNetworkAnchorsTableConnection_.rwget ().cref ().AddOrUpdate (newAnchor);
    lk.rwref ().Add (newAnchor.fID, newAnchor);
    return newAnchor;
}

NetworkInterfaceAnchor Mgr::FindOrCreateNetworkInterfaceAnchor (const NetworkInterfaceIdentity& identity)
{
    Debug::TimingTrace ttrc{"FindOrCreateNetworkInterfaceAnchor", 1ms}; // sb very quick
    auto               lk = fCachedNetworkInterfaceAnchors_.rwget ();
    if (auto i = lk.cref ().MappedValues ().First ([&] (const NetworkInterfaceAnchor& a) { return a.fIdentity == identity; })) {
        return *i;
    }
    NetworkInterfaceAnchor newAnchor{.fID = GUID::GenerateNew (), .fIdentity = identity, .fCreatedAt = DateTime::Now ()};
    fNetworkInterfaceAnchorsTableConnection_.rwget ().cref ().AddOrUpdate (newAnchor);
    lk.rwref ().Add (newAnchor.fID, newAnchor);
    return newAnchor;
}

bool Mgr::SetDeviceUserSettings (const GUID& id, const std::optional<Device::UserOverridesType>& settings)
{
    Debug::TimingTrace ttrc{"IntegratedModel ... SetDeviceUserSettings", 100ms};
    // first check if legit id, and then store
    // @todo check if good id and throw if not...
    auto lk = fCachedDeviceUserSettings_.rwget ();
    if (settings) {
        if (lk.cref ().Lookup (id) != settings) {
            fDeviceUserSettingsTableConnection_.rwget ().cref ().AddOrUpdate (ExternalDeviceUserSettingsElt_{id, *settings});
            lk.rwref ().Add (id, *settings);
            return true;
        }
        return false;
    }
    else {
        fDeviceUserSettingsTableConnection_.rwget ().cref ().Remove (id.As<String> ());
        return lk.rwref ().RemoveIf (id);
    }
}

bool Mgr::SetNetworkUserSettings (const GUID& id, const std::optional<Network::UserOverridesType>& settings)
{
    Debug::TimingTrace ttrc{"IntegratedModel ... SetNetworkUserSettings", 100ms};
    // first check if legit id, and then store
    // @todo check if good id and throw if not...
    auto lk = fCachedNetworkUserSettings_.rwget ();
    if (settings) {
        if (lk.cref ().Lookup (id) != settings) {
            fNetworkUserSettingsTableConnection_.rwget ().cref ().AddOrUpdate (ExternalNetworkUserSettingsElt_{id, *settings});
            lk.rwref ().Add (id, *settings);
            return true;
        }
        return false;
    }
    else {
        fNetworkUserSettingsTableConnection_.rwget ().cref ().Remove (id.As<String> ());
        return lk.rwref ().RemoveIf (id);
    }
}

void Mgr::StoreEvent (const Event& event)
{
    auto lk = fCachedEvents_.rwget ();
    fEventsTableConnection_.rwget ().cref ().AddOrUpdate (event);
    lk.rwref ().Add (event.fID, event);
}

void Mgr::RemoveEvent (const GUID& id)
{
    auto lk = fCachedEvents_.rwget ();
    fEventsTableConnection_.rwget ().cref ().Remove (id.As<String> ());
    lk.rwref ().RemoveIf (id);
}

namespace {
    // a key's field not known: an empty value
    template <typename T>
    bool Unknown_ (const T& v)
    {
        if constexpr (requires (const T& x) { x.has_value (); }) {
            return not v.has_value () or Unknown_ (*v);
        }
        else if constexpr (requires (const T& x) { x.empty (); }) {
            return v.empty ();
        }
        else {
            return false;
        }
    }
    // a field of one snapshot's key, seen as *v, then as later: false if both are known and differ; else *v is what is known
    template <typename T>
    bool CombineInto_ (T* v, const T& later)
    {
        if (*v == later or Unknown_ (later)) {
            return true;
        }
        if (Unknown_ (*v)) {
            *v = later;
            return true;
        }
        return false;
    }
}

Mgr::NetworkInterfaceKey_::NetworkInterfaceKey_ (const NetworkInterface& n)
    : fPlatformInterfaceID{n.fInternalInterfaceID}
    , fType{n.fType}
    , fHardwareAddress{n.fHardwareAddress}
    , fFriendlyName{n.fFriendlyName}
    , fDescription{n.fDescription}
{
}

auto Mgr::NetworkInterfaceKey_::CombinedWith (const NetworkInterfaceKey_& later) const -> optional<NetworkInterfaceKey_>
{
    NetworkInterfaceKey_ r = *this;
    if (CombineInto_ (&r.fPlatformInterfaceID, later.fPlatformInterfaceID) and CombineInto_ (&r.fType, later.fType) and
        CombineInto_ (&r.fHardwareAddress, later.fHardwareAddress) and CombineInto_ (&r.fFriendlyName, later.fFriendlyName) and
        CombineInto_ (&r.fDescription, later.fDescription)) {
        return r;
    }
    return nullopt;
}

Mgr::NetworkKey_::NetworkKey_ (const Network& n)
    : fAddressRanges{n.fNetworkAddresses}
    , fGateways{n.fGateways}
    , fGatewayHardwareAddresses{n.fGatewayHardwareAddresses}
    , fExternalAddresses{n.fExternalAddresses}
    , fInterfaces{n.fAttachedInterfaces}
{
}

auto Mgr::NetworkKey_::CombinedWith (const NetworkKey_& later) const -> optional<NetworkKey_>
{
    NetworkKey_ r = *this;
    if (CombineInto_ (&r.fAddressRanges, later.fAddressRanges) and CombineInto_ (&r.fGateways, later.fGateways) and
        CombineInto_ (&r.fGatewayHardwareAddresses, later.fGatewayHardwareAddresses) and
        CombineInto_ (&r.fExternalAddresses, later.fExternalAddresses) and CombineInto_ (&r.fInterfaces, later.fInterfaces)) {
        return r;
    }
    return nullopt;
}

Mgr::DeviceKey_::DeviceKey_ (const Device& d)
    : fHardwareAddresses{d.GetHardwareAddresses ()}
{
    if (fHardwareAddresses.empty ()) {
        fInternetAddresses = d.GetInternetAddresses ();
    }
}

auto Mgr::DeviceKey_::CombinedWith (const DeviceKey_& later) const -> optional<DeviceKey_>
{
    // a device known only by its IPs that Discovery joined with one sharing an IP, which knew its hardware address
    if (*this == later or (fHardwareAddresses.empty () and not later.fHardwareAddresses.empty ())) {
        return later;
    }
    return nullopt;
}

namespace {
    // the snapshot of the object Discovery has with this ID, seen now with key: its current one while the keys combine (the
    // same, but for what one of them does not know), else a new one, started now
    template <typename CURRENT_SNAPSHOT, typename KEY>
    CURRENT_SNAPSHOT UpdateCurrentSnapshot_ (Mapping<GUID, CURRENT_SNAPSHOT>* current, const GUID& discoveryID, const KEY& key)
    {
        optional<CURRENT_SNAPSHOT> c = current->Lookup (discoveryID);
        if (optional<KEY> combined = c ? c->fKey.CombinedWith (key) : nullopt) {
            if (c->fKey != *combined) {
                c->fKey = *combined;
                current->Add (discoveryID, *c);
            }
        }
        else {
            c = CURRENT_SNAPSHOT{.fKey = key, .fID = GUID::GenerateNew (), .fStartedAt = c ? DateTime::Now () : DateTime::kMin};
            current->Add (discoveryID, *c);
        }
        return *c;
    }

    // the IDs of Discovery's objects, as the IDs of their current snapshots - one with none yet left out
    template <typename CURRENT_SNAPSHOT>
    Set<GUID> MapToSnapshotIDs_ (const Set<GUID>& discoveryIDs, const Mapping<GUID, CURRENT_SNAPSHOT>& current)
    {
        Set<GUID> result;
        for (const GUID& i : discoveryIDs) {
            if (optional<CURRENT_SNAPSHOT> c = current.Lookup (i)) {
                result += c->fID;
            }
        }
        return result;
    }

    // the part of seen from since on, a snapshot's share of what its object has been seen
    optional<Range<DateTime>> SeenSince_ (const optional<Range<DateTime>>& seen, const DateTime& since)
    {
        if (not seen or seen->GetUpperBound () < since) {
            return nullopt;
        }
        return Range<DateTime>{max (seen->GetLowerBound (), since), seen->GetUpperBound (), Traversal::RangeOpenness::eFullyClosed};
    }
}

auto Mgr::GetCurrentSnapshots_ (SnapshotKind_ upTo) -> CurrentSnapshotObjects_
{
    CurrentSnapshotObjects_ result;
    // Discovery is read under the lock, so callers' views of it are applied in the order they were taken: a key changing
    // back and forth would start a snapshot each time
    auto current = fCurrentSnapshots_.rwget ();
    for (NetworkInterface ni : FromDiscovery::GetNetworkInterfaces ()) {
        ni.fID = UpdateCurrentSnapshot_ (&current.rwref ().fNetworkInterfaces, ni.fID, NetworkInterfaceKey_{ni}).fID;
        result.fNetworkInterfaces += ni;
    }
    if (upTo == SnapshotKind_::eNetworkInterfaces) {
        return result;
    }
    for (Network n : FromDiscovery::GetNetworks ()) {
        CurrentSnapshot_<NetworkKey_> c = UpdateCurrentSnapshot_ (&current.rwref ().fNetworks, n.fID, NetworkKey_{n});
        n.fID                           = c.fID;
        n.fAttachedInterfaces           = MapToSnapshotIDs_ (n.fAttachedInterfaces, current.cref ().fNetworkInterfaces);
        if (optional<Range<DateTime>> seen = SeenSince_ (n.fSeen, c.fStartedAt)) {
            n.fSeen = *seen;
        }
        result.fNetworks += n;
    }
    if (upTo == SnapshotKind_::eNetworks) {
        return result;
    }
    for (Device d : FromDiscovery::GetDevices ()) {
        CurrentSnapshot_<DeviceKey_>         c = UpdateCurrentSnapshot_ (&current.rwref ().fDevices, d.fID, DeviceKey_{d});
        Mapping<GUID, NetworkAttachmentInfo> attachedNetworks;
        for (const KeyValuePair<GUID, NetworkAttachmentInfo>& i : d.fAttachedNetworks) {
            if (optional<CurrentSnapshot_<NetworkKey_>> network = current.cref ().fNetworks.Lookup (i.fKey)) {
                attachedNetworks.Add (network->fID, i.fValue);
            }
        }
        d.fID               = c.fID;
        d.fAttachedNetworks = attachedNetworks;
        if (d.fAttachedNetworkInterfaces) {
            d.fAttachedNetworkInterfaces = MapToSnapshotIDs_ (*d.fAttachedNetworkInterfaces, current.cref ().fNetworkInterfaces);
        }
        d.fSeen.fARP       = SeenSince_ (d.fSeen.fARP, c.fStartedAt);
        d.fSeen.fCollector = SeenSince_ (d.fSeen.fCollector, c.fStartedAt);
        d.fSeen.fICMP      = SeenSince_ (d.fSeen.fICMP, c.fStartedAt);
        d.fSeen.fTCP       = SeenSince_ (d.fSeen.fTCP, c.fStartedAt);
        d.fSeen.fUDP       = SeenSince_ (d.fSeen.fUDP, c.fStartedAt);
        result.fDevices += d;
    }
    return result;
}

optional<GUID> Mgr::GetCurrentDeviceSnapshotID (const GUID& discoveryDeviceID) const
{
    if (optional<CurrentSnapshot_<DeviceKey_>> c = fCurrentSnapshots_.cget ().cref ().fDevices.Lookup (discoveryDeviceID)) {
        return c->fID;
    }
    return nullopt;
}

optional<GUID> Mgr::GetDiscoveryDeviceID (const GUID& deviceSnapshotID) const
{
    if (optional<KeyValuePair<GUID, CurrentSnapshot_<DeviceKey_>>> i = fCurrentSnapshots_.cget ().cref ().fDevices.First (
            [&] (const KeyValuePair<GUID, CurrentSnapshot_<DeviceKey_>>& c) { return c.fValue.fID == deviceSnapshotID; })) {
        return i->fKey;
    }
    return nullopt;
}

void Mgr::_StartBackgroundThread ()
{
    Require (fDatabaseSyncThread_ == nullptr);
    fDatabaseSyncThread_ = Thread::New ([this] () { BackgroundDatabaseThread_ (); }, Thread::eAutoStart, "BackgroundDatabaseThread"sv);
}

void Mgr::BackgroundDatabaseThread_ ()
{
    Debug::TraceContextBumper ctx{"BackgroundDatabaseThread_ loop"};
    _OneTimeStartupLoadDB (); // if this fails we fail (has internal retry where appropriate)
    while (true) {
        try {
            // periodically write the latest discovered data to the database: the current snapshots (Documentation/Design.md,
            // "Step 2 in detail")
            Debug::TraceContextBumper ctx1{"inner loop"};

            CurrentSnapshotObjects_ current = GetCurrentSnapshots_ (SnapshotKind_::eDevices);
            current.fNetworkInterfaces.Apply ([&] (const Model::NetworkInterface& ni) {
                NetworkInterfaceSnapshot s{ni, fInstance_.fID, fRunID_};
                fNetworkInterfaceSnapshotTableConnection_.AddOrUpdate (s);
                fDBNetworkInterfaceSnapshots_.rwget ()->Add (s.fID, s);
            });
            current.fNetworks.Apply ([&] (const Model::Network& n) {
                NetworkSnapshot s{n, fInstance_.fID, fRunID_};
                fNetworkSnapshotTableConnection_.AddOrUpdate (s);
                fDBNetworkSnapshots_.rwget ()->Add (s.fID, s);
            });
            current.fDevices.Apply ([&] (const Model::Device& d) {
                DeviceSnapshot s{d, fInstance_.fID, fRunID_};
                fDeviceSnapshotTableConnection_.AddOrUpdate (s);
                fDBDeviceSnapshots_.rwget ()->Add (s.fID, s);
            });
            StoreMeasurements_ ();

            if (auto backupCfg = BackendApp::Common::gAppConfiguration->fBackupData) {
                BackupDB2_ (backupCfg->fFile);
            }
            UpdateRoundTripAverages_ ();

            // only update periodically
            Execution::Sleep (30s);
        }
        catch (const Thread::AbortException&) {
            Execution::ReThrow ();
        }
        catch (...) {
            Logger::sThe.Log (Logger::eWarning, "Database update: ignoring exception in BackgroundDatabaseThread_ loop (will retry in 30 seconds): {}"_f,
                              current_exception ());
            Execution::Sleep (30s);
        }
    }
}

void Mgr::StoreMeasurements_ ()
{
    Time::Date today = DateTime::NowUTC ().GetDate ();
    for (const auto& [series, interval] : Discovery::MeasurementsMgr::sThe.TakeFinishedIntervals ()) {
        Time::Date     day = interval.fStart.GetDate ();
        String         id  = MakeMeasurementDayID_ (fInstance_.fID, series, day, interval.fLength);
        MeasurementDay d   = [&] () {
            if (optional<MeasurementDay> o = fCurrentMeasurementDays_.Lookup (id)) {
                return *o;
            }
            if (optional<MeasurementDay> o = fMeasurementDayTableConnection_.cget ().cref ().Get (id)) {
                return *o; // a day begun before a restart
            }
            return MeasurementDay{.fID              = id,
                                  .fObserver        = fInstance_.fID,
                                  .fSeries          = FromDiscovery::ToModel (series),
                                  .fDay             = day,
                                  .fIntervalSeconds = static_cast<unsigned int> (interval.fLength.count ())};
        }();
        SetInterval_ (&d, interval);
        fMeasurementDayTableConnection_.rwget ().cref ().AddOrUpdate (d);
        fCurrentMeasurementDays_.Add (id, d);
        if (IsRoundTrip_ (d.fSeries.fKind)) {
            auto roundTripDays = fRoundTripDays_.rwget ();
            if (optional<Mapping<String, MeasurementDay>> ofDay = roundTripDays->Lookup (day)) { // else it is read later, this with it
                ofDay->Add (id, AsRoundTripDay_ (d));
                roundTripDays->Add (day, *ofDay);
            }
        }
    }
    fCurrentMeasurementDays_.RemoveAll ([&] (const KeyValuePair<String, MeasurementDay>& kv) { return kv.fValue.fDay < today; });
}

Sequence<MeasurementDay> Mgr::GetMeasurementDays (const Time::Date& day) const
{
    // the day as stored: a string, compared as such in SQL (SQLite) or JSON (the directory database)
    namespace FE = Document::FilterElements;
    Document::Filter onDay{Sequence<FE::Operation>{FE::Equals{.fLHS = FE::FieldName{"day"sv}, .fRHS = FE::Value{VariantValue{day}.As<String> ()}}}};
    return fMeasurementDayTableConnection_.cget ().cref ().GetAll (onDay);
}

Mapping<String, MeasurementDay> Mgr::ReadRoundTripDay_ (const Time::Date& day) const
{
    Mapping<String, MeasurementDay> result;
    for (const MeasurementDay& d : GetMeasurementDays (day)) {
        if (d.fObserver == fInstance_.fID and IsRoundTrip_ (d.fSeries.fKind)) {
            result.Add (d.fID, AsRoundTripDay_ (d));
        }
    }
    return result;
}

void Mgr::UpdateRoundTripAverages_ ()
{
    using DaysByID_   = Mapping<String, MeasurementDay>;
    Time::Date today  = DateTime::NowUTC ().GetDate ();
    Time::Date oldest = today - static_cast<int> (kRoundTripAveragesDays - 1);
    fRoundTripDays_.rwget ()->RemoveAll ([&] (const KeyValuePair<Time::Date, DaysByID_>& kv) { return kv.fKey < oldest; });
    // read once: this thread stores all that changes a day later (StoreMeasurements_)
    constexpr unsigned int kReadPerCall = 2;
    unsigned int           read         = 0;
    for (Time::Date day = today; day >= oldest; day = day - 1) {
        if (not fRoundTripDays_.cget ()->ContainsKey (day)) {
            if (read == kReadPerCall) {
                return; // the rest at the next calls
            }
            fRoundTripDays_.rwget ()->Add (day, ReadRoundTripDay_ (day));
            ++read;
        }
    }
    Time::TimePointSeconds now = Time::GetTickCount ();
    if (fRoundTripAveragesAt_ and now - *fRoundTripAveragesAt_ < 1h) {
        return;
    }
    vector<RoundTripAverages> all;
    auto                      add = [&] (const MeasurementDay& d) {
        auto i = ranges::find_if (all, [&] (const RoundTripAverages& a) { return a.fSeries == d.fSeries; });
        if (i == all.end ()) {
            i = all.insert (all.end (), RoundTripAverages{.fSeries = d.fSeries});
        }
        time_t start = DateTime{d.fDay, Time::TimeOfDay{0}, Time::Timezone::kUTC}.As<time_t> ();
        for (const optional<double>& v : d.fAverage) {
            if (v) {
                i->fIntervals += RoundTripAverages::Interval{.fStart = start, .fSeconds = d.fIntervalSeconds, .fAverage = *v};
            }
            start += d.fIntervalSeconds;
        }
    };
    GetRoundTripDays (oldest).Apply (add);
    fRoundTripAverages_.store (Sequence<RoundTripAverages>{all});
    fRoundTripAveragesAt_ = now;
}

auto Mgr::GetRoundTripAverages () const -> optional<Sequence<RoundTripAverages>>
{
    return fRoundTripAverages_.load ();
}

Sequence<MeasurementDay> Mgr::GetRoundTripDays (const Time::Date& since) const
{
    Sequence<MeasurementDay> result;
    for (const auto& [day, ofDay] : fRoundTripDays_.load ()) {
        if (day >= since) {
            result.AppendAll (ofDay.MappedValues ());
        }
    }
    return result;
}

Sequence<MeasurementDay> Mgr::GetRoundTripDay (const Time::Date& day) const
{
    if (optional<Mapping<String, MeasurementDay>> ofDay = fRoundTripDays_.cget ()->Lookup (day)) {
        return Sequence<MeasurementDay>{ofDay->MappedValues ()};
    }
    return Sequence<MeasurementDay>{ReadRoundTripDay_ (day).MappedValues ()};
}

Settings Mgr::GetSettings () const
{
    return fSettings_.load ();
}

void Mgr::SetSettings (const Settings& settings)
{
    Require (settings.FindProblem () == nullopt);
    auto lk = fSettings_.rwget (); // held throughout, so the database, fSettings_ and Discovery get the same settings
    fSettingsTableConnection_.rwget ().cref ().AddOrUpdate (SettingsRecord_{.fID = kSettingsID_, .fSettings = settings});
    lk.rwref () = settings;
    Discovery::MeasurementsMgr::sThe.SetOptions (ToDiscovery_ (settings.fMeasurements));
}

void Mgr::BackupDB2_ (const filesystem::path& backupFile)
{
    Debug::TraceContextBumper ctx{"IntegratedModel::Private_::DBAccess::Mgr::BackupDB2_"};
    try {
        using namespace Database;
        using namespace Database::Document;

        filesystem::path fullBackupFileName = backupFile;
        if (fullBackupFileName.empty ()) {
            fullBackupFileName = "backup.json"sv;
        }
        if (fullBackupFileName.is_relative ()) {
            fullBackupFileName = BackendApp::Common::GetDataDirectory () / fullBackupFileName;
        }

        LocalDocumentDB::Options options{.fInternallySynchronizedLetter = Execution::eInternallySynchronized,
                                         .fStorage                      = LocalDocumentDB::Options::SingleFileStorage{
                                             .fFile             = fullBackupFileName,
                                             .fForceCreateNew   = true,
                                             .fFlushOnEachWrite = false,
                                             .fSerialization = make_tuple (DataExchange::Variant::JSON::Reader{},
                                                                           DataExchange::Variant::JSON::Writer{DataExchange::Variant::JSON::Writer::Options{
                                                                               .fPrettyPrint = true, .fCanonicalize = true}})}};
        auto db = LocalDocumentDB::New (options);

        BackendApp::Common::BLOBMgr::sThe.BackupTo (db);

        ObjectCollection::Ptr<DeviceAnchor> deviceAnchors =
            ObjectCollection::New<DeviceAnchor> (db.CreateCollection ("DeviceAnchors"sv), kDBObjectMapper_);
        ObjectCollection::Ptr<NetworkAnchor> networkAnchors =
            ObjectCollection::New<NetworkAnchor> (db.CreateCollection ("NetworkAnchors"sv), kDBObjectMapper_);
        ObjectCollection::Ptr<NetworkInterfaceAnchor> networkInterfaceAnchors =
            ObjectCollection::New<NetworkInterfaceAnchor> (db.CreateCollection ("NetworkInterfaceAnchors"sv), kDBObjectMapper_);
        ObjectCollection::Ptr<ExternalDeviceUserSettingsElt_> deviceUserSettings =
            ObjectCollection::New<ExternalDeviceUserSettingsElt_> (db.CreateCollection ("DeviceUserSettings"sv), kDBObjectMapper_);
        ObjectCollection::Ptr<ExternalNetworkUserSettingsElt_> networkUserSettingsTableConnection_ =
            ObjectCollection::New<ExternalNetworkUserSettingsElt_> (db.CreateCollection ("NetworkUserSettings"sv), kDBObjectMapper_);
        ObjectCollection::Ptr<Event> events = ObjectCollection::New<Event> (db.CreateCollection ("Events"sv), kDBObjectMapper_);
        ObjectCollection::Ptr<InstanceRecord_> instance = ObjectCollection::New<InstanceRecord_> (db.CreateCollection ("Instance"sv), kDBObjectMapper_);
        ObjectCollection::Ptr<DeviceSnapshot> deviceSnapshots =
            ObjectCollection::New<DeviceSnapshot> (db.CreateCollection ("DeviceSnapshots"sv), kDBObjectMapper_);
        ObjectCollection::Ptr<NetworkSnapshot> networkSnapshots =
            ObjectCollection::New<NetworkSnapshot> (db.CreateCollection ("NetworkSnapshots"sv), kDBObjectMapper_);
        ObjectCollection::Ptr<NetworkInterfaceSnapshot> networkInterfaceSnapshots =
            ObjectCollection::New<NetworkInterfaceSnapshot> (db.CreateCollection ("NetworkInterfaceSnapshots"sv), kDBObjectMapper_);

        fCachedDeviceAnchors_.load ().MappedValues ().Apply ([&] (const DeviceAnchor& i) { deviceAnchors.Add (i); });
        fCachedNetworkAnchors_.load ().MappedValues ().Apply ([&] (const NetworkAnchor& i) { networkAnchors.Add (i); });
        fCachedNetworkInterfaceAnchors_.load ().MappedValues ().Apply (
            [&] (const NetworkInterfaceAnchor& i) { networkInterfaceAnchors.Add (i); });
        fCachedDeviceUserSettings_.load ().Apply ([&] (const KeyValuePair<GUID, Device::UserOverridesType>& i) {
            deviceUserSettings.Add (ExternalDeviceUserSettingsElt_{.fDeviceID = i.fKey, .fUserSettings = i.fValue});
        });
        fCachedNetworkUserSettings_.load ().Apply ([&] (const KeyValuePair<GUID, Network::UserOverridesType>& i) {
            networkUserSettingsTableConnection_.Add (ExternalNetworkUserSettingsElt_{.fNetworkID = i.fKey, .fUserSettings = i.fValue});
        });
        fCachedEvents_.load ().MappedValues ().Apply ([&] (const Event& i) { events.Add (i); });
        instance.Add (fInstance_);
        fDBDeviceSnapshots_.load ().MappedValues ().Apply ([&] (const DeviceSnapshot& i) { deviceSnapshots.Add (i); });
        fDBNetworkSnapshots_.load ().MappedValues ().Apply ([&] (const NetworkSnapshot& i) { networkSnapshots.Add (i); });
        fDBNetworkInterfaceSnapshots_.load ().MappedValues ().Apply (
            [&] (const NetworkInterfaceSnapshot& i) { networkInterfaceSnapshots.Add (i); });
        db.Flush ();

        static bool sNotedFilenameOnce_{false};
        if (not sNotedFilenameOnce_) {
            sNotedFilenameOnce_ = true;
            Logger::sThe.Log (Logger::eInfo, "Backed up database to file {} (will repeat roughly every 30 seconds)"_f, fullBackupFileName);
        }
    }
    catch (const Thread::AbortException&) {
        Execution::ReThrow ();
    }
    catch (...) {
        Logger::sThe.Log (Logger::eError, "Failed to backup database to file {}: {}"_f, backupFile, current_exception ());
    }
}

void Mgr::_OneTimeStartupLoadDB ()
{
    /*
     *  Considered loading this from CTOR, but then the rest of APP load would be delayed by this DB load. Better to
     *  let what can startup do so, and just block the webservices and things that depend on database load 
     *  elsewhere.
     */
    Debug::TraceContextBumper ctx{"_OneTimeStartupLoadDB"};
    while (true) {
        try {
            Debug::TimingTrace ttrc{"...initial load of the snapshots from database ", 1s};
            fDBNetworkInterfaceSnapshots_.store (fNetworkInterfaceSnapshotTableConnection_.GetAll ().Map<Mapping<GUID, NetworkInterfaceSnapshot>> (
                [] (const NetworkInterfaceSnapshot& i) { return KeyValuePair<GUID, NetworkInterfaceSnapshot>{i.fID, i}; }));
            fDBNetworkSnapshots_.store (fNetworkSnapshotTableConnection_.GetAll ().Map<Mapping<GUID, NetworkSnapshot>> (
                [] (const NetworkSnapshot& i) { return KeyValuePair<GUID, NetworkSnapshot>{i.fID, i}; }));
            fDBDeviceSnapshots_.store (fDeviceSnapshotTableConnection_.GetAll ().Map<Mapping<GUID, DeviceSnapshot>> (
                [] (const DeviceSnapshot& i) { return KeyValuePair<GUID, DeviceSnapshot>{i.fID, i}; }));
            return;
        }
        catch (const Thread::AbortException&) {
            Execution::ReThrow ();
        }
        catch (...) {
            Logger::sThe.Log (Logger::eError, "Failed to read the snapshots from the database (will retry in 10 seconds): {}"_f, current_exception ());
            Execution::Sleep (10s);
        }
    }
}

uintmax_t Mgr::GetDBFileSize () const
{
    return this->fDB_.GetFileSize ();
}
