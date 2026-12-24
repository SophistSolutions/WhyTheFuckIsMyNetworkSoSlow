/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <algorithm>
#include <atomic>
#include <map>

#include "Stroika/Foundation/Cache/TimedCache.h"
#include "Stroika/Foundation/Characters/RegularExpression.h"
#include "Stroika/Foundation/Common/GUID.h"
#include "Stroika/Foundation/Common/KeyValuePair.h"
#include "Stroika/Foundation/Containers/KeyedCollection.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/DataExchange/ObjectVariantMapper.h"
#include "Stroika/Foundation/Debug/TimingTrace.h"
#include "Stroika/Foundation/Execution/Logger.h"

#include "../../Common/BLOBMgr.h"
#include "../../Common/EthernetMACAddressOUIPrefixes.h"

#include "../../Discovery/Devices.h"
#include "../../Discovery/NetworkInterfaces.h"
#include "../../Discovery/Networks.h"
#include "../../Discovery/PortScanner.h"

#include "RolledUpDevices.h"

using namespace std;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Common;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Memory;
using namespace Stroika::Foundation::IO::Network;
using namespace Stroika::Foundation::IO::Network::HTTP;

using namespace WhyTheFuckIsMyNetworkSoSlow;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices;

using Stroika::Foundation::Common::GUID;

using BackendApp::Common::PrioritizedName;
using BackendApp::Common::PrioritizedNames;

using WebServices::Model::Device;
using WebServices::Model::DeviceCollection;
using WebServices::Model::Network;
using WebServices::Model::NetworkAttachmentInfo;
using WebServices::Model::NetworkCollection;
using WebServices::Model::NetworkInterface;
using WebServices::Model::NetworkInterfaceCollection;

using IntegratedModel::Private_::RolledUpDevices;
using IntegratedModel::Private_::DBAccess::DeviceAnchor;

namespace {
    // Counts InvalidateCache calls - changes of user settings: a cache fill recomputes a rollup whose fUserSettingsGeneration_
    // differs, so InvalidateCache itself is cheap and takes no lock
    atomic<unsigned int> sUserSettingsGeneration_{0};

    // fStarterRollups_: an empty rollup for each anchor and each user-settings record, with its ID and user settings
    DeviceCollection MakeStarterRollups_ (const Mapping<GUID, DeviceAnchor>& anchors, const Mapping<GUID, Device::UserOverridesType>& userOverrides)
    {
        Set<GUID> ids{anchors.Keys ()};
        ids += userOverrides.Keys ();
        return ids.Map<DeviceCollection> ([&] (const GUID& id) {
            Device d;
            d.fID            = id;
            d.fUserOverrides = userOverrides.Lookup (id);
            if (d.fUserOverrides and d.fUserOverrides->fName) {
                d.fNames.Add (*d.fUserOverrides->fName, 500);
            }
            return d;
        });
    }
}

/*
 ********************************************************************************
 ******************** IntegratedModel::Private_::RolledUpDevices ****************
 ********************************************************************************
 */

RolledUpDevices::RolledUpDevices (DBAccess::Mgr* dbAccessMgr, const Iterable<Device>& devices2MergeIn,
                                  const Mapping<GUID, DBAccess::DeviceAnchor>& anchors, const Mapping<GUID, Device::UserOverridesType>& userOverrides,
                                  const RolledUpNetworks& useRolledUpNetworks, const RolledUpNetworkInterfaces& useNetworkInterfaceRollups)
    : fAnchors_{anchors}
    , fStarterRollups_{MakeStarterRollups_ (anchors, userOverrides)}
    , fUseRolledUpNetworks{useRolledUpNetworks}
    , fUseNetworkInterfaceRollups{useNetworkInterfaceRollups}
{
    MergeIn (dbAccessMgr, devices2MergeIn);
}

auto RolledUpDevices::MapAggregatedID2ItsRollupID (const GUID& aggregatedDeviceID) const -> optional<GUID>
{
    return fRaw2RollupIDMap_.Lookup (aggregatedDeviceID);
}

optional<Device> RolledUpDevices::GetAggregatedDevice (const GUID& aggregatedDeviceID) const
{
    return fRawDevices_.Lookup (aggregatedDeviceID);
}

optional<Sequence<Device>> RolledUpDevices::GetAggregatedDevices (const GUID& rollupID) const
{
    optional<Device> rollup = fRolledUpDevices.Lookup (rollupID);
    if (not rollup) {
        return nullopt;
    }
    Sequence<Device> result;
    for (const GUID& id : rollup->fAggregatesReversibly.value_or (Set<GUID>{})) {
        if (optional<Device> d = fRawDevices_.Lookup (id)) {
            d->fAttachedNetworks = MapAggregatedAttachments2Rollups_ (d->fAttachedNetworks);
            if (d->fAttachedNetworkInterfaces) {
                d->fAttachedNetworkInterfaces = fUseNetworkInterfaceRollups.MapAggregatedID2ItsRollupID (*d->fAttachedNetworkInterfaces);
            }
            result += *d;
        }
    }
    return result;
}

void RolledUpDevices::ResetAnchorsAndUserOverrides_ (DBAccess::Mgr* dbAccessMgr, const Mapping<GUID, DBAccess::DeviceAnchor>& anchors,
                                                     const Mapping<GUID, Device::UserOverridesType>& userOverrides)
{
    RequireNotNull (dbAccessMgr);
    fAnchors_        = anchors;
    fStarterRollups_ = MakeStarterRollups_ (anchors, userOverrides);
    RecomputeAll_ (dbAccessMgr);
}

void RolledUpDevices::MergeIn (DBAccess::Mgr* dbAccessMgr, const Iterable<Device>& devices2MergeIn)
{
    RequireNotNull (dbAccessMgr);
    fRawDevices_ += devices2MergeIn;
    bool anyFailed = false;
    for (const Device& d : devices2MergeIn) {
        if (MergeIn_ (dbAccessMgr, d) == PassFailType_::eFail) {
            anyFailed = true;
            break;
        }
    }
    if (anyFailed) {
        RecomputeAll_ (dbAccessMgr);
    }
}

RolledUpDevices RolledUpDevices::GetCached (DBAccess::Mgr* dbAccessMgr, Time::DurationSeconds allowedStaleness)
{
    RequireNotNull (dbAccessMgr);
    Debug::TraceContextBumper ctx{Stroika_Foundation_Debug_OptionalizeTraceArgs (L"...RolledUpDevices::GetCached")};
    Debug::TimingTrace        ttrc{L"...RolledUpDevices::GetCached", 1s};
    // SynchronizedCallerStalenessCache object just assures one rollup RUNS internally at a time, and
    // that two calls in rapid succession, the second call re-uses the previous value
    static Cache::SynchronizedTimedCache<void, RolledUpDevices> sCache_;
    // Disable this cache setting due to https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/23
    // See also
    //      https://stroika.atlassian.net/browse/STK-906 - possible enhancement to this configuration to work better avoiding
    //      See https://stroika.atlassian.net/browse/STK-907 - about needing some new mechanism in Stroika for deadlock detection/avoidance.
    // sCache_.fHoldWriteLockDuringCacheFill = true; // so only one call to filler lambda at a time
    // NOW testable with TRAITS on TimedCache!!! --LGP 2026-03-27
    // BUT because of DEADLOCK issue noted below - probably should explicitly set to FALSE (already defaults to false) --LGP 2026-03-27
    auto cacheFiller = [dbAccessMgr, allowedStaleness] () -> RolledUpDevices {
        Debug::TraceContextBumper ctx{Stroika_Foundation_Debug_OptionalizeTraceArgs ("...RolledUpDevices::GetCached...cachefiller")};
        Debug::TimingTrace        ttrc{L"RolledUpDevices::GetCached...cachefiller", 1s};

        auto rolledUpNetworks = RolledUpNetworks::GetCached (dbAccessMgr, allowedStaleness * 3.0); // longer allowedStaleness cuz we dont care much about this and the parts
                                                                                                   // we look at really dont change
        auto rolledUpNetworkInterfacess = RolledUpNetworkInterfaces::GetCached (dbAccessMgr, allowedStaleness * 3.0); // longer allowedStaleness cuz we dont care much about this and the parts
        // we look at really dont change

        // Start with the existing rolled up objects
        // and merge in any more recent discovery changes
        unsigned int    userSettingsGeneration = sUserSettingsGeneration_; // read before the user settings it vouches for
        RolledUpDevices result                 = [&] () {
            auto lk = sRolledUpDevicesSoFar_.cget ();
            if (lk.cref () == nullopt) {
                dbAccessMgr->CheckDatabaseLoadCompleted ();
                // @todo add more stuff here - empty preset rules from DB
                // merge two tables - ID to fingerprint and user settings tables and store those in this rollup early
                // maybe make CTOR for rolledupnetworks take in ital DB netwworks and rules, and have copyis CTOR taking orig networks and new rules?
                RolledUpDevices initialDBDevices{dbAccessMgr,
                                                 DBAccess::GetSnapshotObjects (dbAccessMgr->GetDeviceSnapshots ()),
                                                 dbAccessMgr->GetDeviceAnchors (),
                                                 dbAccessMgr->GetDeviceUserSettings (),
                                                 rolledUpNetworks,
                                                 rolledUpNetworkInterfacess};
                initialDBDevices.fUserSettingsGeneration_ = userSettingsGeneration;
                return initialDBDevices;
            }
            else {
                // the stored rollup holds the network and interface rollups of its first fill: give it the current ones, or
                // devices on a network or interface seen since then would not map to their rollups
                RolledUpDevices r             = *lk.cref ();
                r.fUseRolledUpNetworks        = rolledUpNetworks;
                r.fUseNetworkInterfaceRollups = rolledUpNetworkInterfacess;
                return r;
            }
        }();
        if (result.fUserSettingsGeneration_ != userSettingsGeneration) {
            result.ResetAnchorsAndUserOverrides_ (dbAccessMgr, dbAccessMgr->GetDeviceAnchors (), dbAccessMgr->GetDeviceUserSettings ());
            result.fUserSettingsGeneration_ = userSettingsGeneration;
        }
        // not sure we want to allow this? @todo consider throwing here or asserting out cuz nets rollup IDs would change after this
        result.MergeIn (dbAccessMgr, dbAccessMgr->GetCurrentDeviceSnapshots ());
        // save here so we can update rollup networks instead of creating anew each time; after an InvalidateCache while this ran,
        // its fUserSettingsGeneration_ is behind, so the next fill applies the new user settings
        sRolledUpDevicesSoFar_.store (result);
        return result;
    };
    // a cached rollup from before the last InvalidateCache (one that returned before this call) is recomputed - whatever
    // allowedStaleness says - so a GET after an edit shows it
    unsigned int    userSettingsGeneration = sUserSettingsGeneration_;
    RolledUpDevices result                 = sCache_.LookupValue (allowedStaleness, cacheFiller);
    if (result.fUserSettingsGeneration_ < userSettingsGeneration) {
        result = cacheFiller ();
        sCache_.Add (result);
    }
    return result;
}

void RolledUpDevices::InvalidateCache ()
{
    ++sUserSettingsGeneration_;
}

auto RolledUpDevices::MergeIn_ (DBAccess::Mgr* dbAccessMgr, const Device& d2MergeIn) -> PassFailType_
{
    // see if it still should be rolled up in the place it was last rolled up as a shortcut
    if (optional<GUID> prevRollupID = fRaw2RollupIDMap_.Lookup (d2MergeIn.fID)) {
        Device rollupDevice = Memory::ValueOf (fRolledUpDevices.Lookup (*prevRollupID)); // must be there cuz in sync with fRaw2RollupIDMap_
        if (ShouldRollup_ (rollupDevice, d2MergeIn)) {
            MergeInUpdate_ (rollupDevice, d2MergeIn);
            return PassFailType_::ePass;
        }
        else {
            return PassFailType_::eFail; // rollup changed, so recompute all
        }
    }
    else {
        // then see if it SHOULD be rolled into an existing rollup device, or into a starter rollup (which it makes a rolled up
        // device), or if we should create a new one
        auto shouldRollup = [&] (const Device& exisingRolledUpDevice) { return ShouldRollup_ (exisingRolledUpDevice, d2MergeIn); };
        if (auto i = fRolledUpDevices.First (shouldRollup)) {
            MergeInUpdate_ (*i, d2MergeIn);
        }
        else if (auto s = fStarterRollups_.First (shouldRollup)) {
            MergeInUpdate_ (*s, d2MergeIn);
        }
        else {
            MergeInNew_ (dbAccessMgr, d2MergeIn);
        }
        return PassFailType_::ePass;
    }
}

void RolledUpDevices::MergeInUpdate_ (const Device& rollupDevice, const Device& newDevice2MergeIn)
{
    Device d2MergeInPatched            = newDevice2MergeIn;
    d2MergeInPatched.fAttachedNetworks = MapAggregatedAttachments2Rollups_ (d2MergeInPatched.fAttachedNetworks);
    Device tmp                         = Device::Rollup (rollupDevice, d2MergeInPatched);

    Assert (tmp.fID == rollupDevice.fID); // rollup cannot change device ID

    tmp.fAttachedNetworkInterfaces = rollupDevice.fAttachedNetworkInterfaces;
    if (newDevice2MergeIn.fAttachedNetworkInterfaces) {
        if (tmp.fAttachedNetworkInterfaces == nullopt) {
            tmp.fAttachedNetworkInterfaces = Set<GUID>{};
        }
        *tmp.fAttachedNetworkInterfaces += fUseNetworkInterfaceRollups.MapAggregatedID2ItsRollupID (*newDevice2MergeIn.fAttachedNetworkInterfaces);
    }

    SetNames_ (&tmp, newDevice2MergeIn);
    DetectPhoneOrTablet_ (&tmp);

    // userSettings already added on first rollup
    fRolledUpDevices += tmp;
    fRaw2RollupIDMap_.Add (newDevice2MergeIn.fID, tmp.fID);
}

void RolledUpDevices::MergeInNew_ (DBAccess::Mgr* dbAccessMgr, const Device& d2MergeIn)
{
    RequireNotNull (dbAccessMgr);
    Assert (not d2MergeIn.fAggregatesReversibly.has_value ());
    Device newRolledUpDevice                = d2MergeIn;
    newRolledUpDevice.fAggregatesReversibly = Set<GUID>{d2MergeIn.fID};
    newRolledUpDevice.fID                   = dbAccessMgr->FindOrCreateDeviceID (d2MergeIn.GetHardwareAddresses ());
    if (GetDevices ().Contains (newRolledUpDevice.fID)) {
        // Should probably never happen, but since depends on data in database, program defensively
        Logger::sThe.Log (Logger::eWarning, "Got rollup device ID from cache that is already in use: {} (for hardware addresses {})"_f,
                          newRolledUpDevice.fID, d2MergeIn.GetHardwareAddresses ());
        newRolledUpDevice.fID = GUID::GenerateNew ();
    }
    newRolledUpDevice.fAttachedNetworks = MapAggregatedAttachments2Rollups_ (newRolledUpDevice.fAttachedNetworks);
    if (d2MergeIn.fAttachedNetworkInterfaces) {
        newRolledUpDevice.fAttachedNetworkInterfaces = fUseNetworkInterfaceRollups.MapAggregatedID2ItsRollupID (*d2MergeIn.fAttachedNetworkInterfaces);
    }
    newRolledUpDevice.fUserOverrides = dbAccessMgr->LookupDevicesUserSettings (newRolledUpDevice.fID);
    SetNames_ (&newRolledUpDevice, d2MergeIn);
    DetectPhoneOrTablet_ (&newRolledUpDevice);
    fRolledUpDevices += newRolledUpDevice;
    fRaw2RollupIDMap_.Add (d2MergeIn.fID, newRolledUpDevice.fID);
}

/*
 *  Phones and tablets announce nothing about what they are. But most have a name that tells - from their maker, or their owner - which
 *  they give the router, so its DNS has it. And an iPhone or iPad has its port open, while it is awake.
 */
void RolledUpDevices::DetectPhoneOrTablet_ (Device* rollup)
{
    RequireNotNull (rollup);
    using enum Device::DeviceType;

    static const String kIOS_     = "iOS"_k;
    static const String kAndroid_ = "Android"_k;
    // What a name (without its domain) says of its device: the first of these that matches
    struct NameRule_ {
        RegularExpression            fName;
        optional<Device::DeviceType> fType;
        optional<String>             fOS;
    };
    static const NameRule_ kNameRules_[] = {
        // iPad, Bobs-iPad
        {RegularExpression{"(.*[-_ ])?ipad([-_ ].*)?"sv, eCaseInsensitive}, eTablet, kIOS_},
        // iPhone, Bobs-iPhone
        {RegularExpression{".*iphone.*"sv, eCaseInsensitive}, ePhone, kIOS_},
        // Galaxy-Tab-S9, Bob-s-Tab-S9, SM-X710, Pixel-Tablet
        {RegularExpression{"(.*[-_ ])?(tab([-_ ].*)?|(pixel|oneplus|redmi|poco|xiaomi)[-_ ](pad|tablet)([-_ ].*)?|sm-[txp]\\d.*)"sv, eCaseInsensitive},
         eTablet, kAndroid_},
        // Pixel-9, Galaxy-S24, SM-S921U, OnePlus-12, Bob-s-S24-Ultra
        {RegularExpression{"(?!.*(watch|buds)).*("
                           "(^|[-_ ])(pixel[-_ ](\\d|fold)|galaxy[-_ ]([samf]\\d|z|note|xcover)|sm-[samfgn]\\d)|"
                           "(^|[-_ ])(moto[-_ ][gez]|(oneplus|redmi|poco)[-_ ])|"
                           "-s-([samf]\\d\\d|z-(fold|flip)|note\\d)"
                           ").*"sv,
                           eCaseInsensitive},
         ePhone, kAndroid_},
        // android-141cf20336d7af74, which can be a TV too
        {RegularExpression{"android([-_ ].*)?"sv, eCaseInsensitive}, nullopt, kAndroid_},
        // Bobs-tablet
        {RegularExpression{"(.*[-_ ])?(tablet|pad)([-_ ].*)?"sv, eCaseInsensitive}, eTablet, nullopt},
        // Bobs-phone
        {RegularExpression{"(?!.*(head|ear|micro|speaker)phone).*phone.*"sv, eCaseInsensitive}, ePhone, nullopt},
    };

    // any other type it is known to have is surer than these guesses
    bool isSomethingElse = rollup->fTypes and rollup->fTypes->Any ([] (Device::DeviceType t) { return t != ePhone and t != eTablet; });

    optional<Device::DeviceType> type;
    optional<String>             os;
    for (const PrioritizedName& n : rollup->fNames) {
        if (type or os or n.fPriority <= PrioritizedNames::kFormerNamePriority) {
            break;
        }
        String name = n.fName.SubString (0, n.fName.Find ('.').value_or (n.fName.size ())); // without its domain, if any
        if (name.size () > 63) {                                                            // the most DNS allows
            continue;
        }
        for (const NameRule_& r : kNameRules_) {
            if (not(r.fType and isSomethingElse) and name.Matches (r.fName)) {
                type = r.fType;
                os   = r.fOS;
                break;
            }
        }
    }

    static const String kAppleDeviceSyncPort_ = "tcp:{}"_f(Discovery::kAppleDeviceSyncPort);
    if (not isSomethingElse and rollup->fOpenPorts and rollup->fOpenPorts->Contains (kAppleDeviceSyncPort_) and
        rollup->GetHardwareAddresses ().Any (BackendApp::Common::IsLocallyAdministeredHardwareAddress)) {
        // an Apple TV has that port open too, but its hardware address is its maker's
        type = type.value_or (ePhone); // or an iPad
        os   = os.value_or (kIOS_);
    }

    if (type) {
        rollup->fTypes = Set<Device::DeviceType>{*type};
    }
    // with no version, what is known came from SSDP: that it is a Linux, which Android is
    if (os and not(rollup->fOperatingSystem and rollup->fOperatingSystem->fFullVersionedOSName)) {
        rollup->fOperatingSystem = WebServices::Model::OperatingSystem{*os};
    }
}

/*
 *  The names a device has now, before those it had. Its records have every name it ever had, so of those from one place (one
 *  priority: PrioritizedNames), the one seen last is its name now, and the others former names.
 *
 *  But all those seen at about that time are its names now: it can be several devices at once here, each with its own - e.g. a
 *  laptop's wired and Wi-Fi addresses, put together by the user - and the one that happens to be seen last keeps changing.
 */
void RolledUpDevices::SetNames_ (Device* rollup, const Device& newDevice2MergeIn)
{
    RequireNotNull (rollup);
    static constexpr Time::DurationSeconds kAtOnce_{10min};

    optional<DateTime> seen;
    if (auto r = newDevice2MergeIn.fSeen.EverSeen ()) {
        seen = r->GetUpperBound ();
    }
    NamesSeen_ names = fNamesSeen_.LookupValue (rollup->fID);
    for (const PrioritizedName& n : newDevice2MergeIn.fNames) {
        optional<DateTime>& lastSeen = names[{n.fPriority, n.fName}];
        lastSeen                     = max (lastSeen, seen);
    }
    fNamesSeen_.Add (rollup->fID, names);

    map<unsigned int, optional<DateTime>> latest; // by priority
    for (const auto& [n, lastSeen] : names) {
        latest[n.first] = max (latest[n.first], lastSeen);
    }
    rollup->fNames = PrioritizedNames{};
    for (const auto& [n, lastSeen] : names) {
        const auto& [priority, name] = n;
        if (lastSeen == latest[priority] or (lastSeen and *latest[priority] - *lastSeen <= kAtOnce_)) {
            rollup->fNames.Add (name, priority);
        }
        else if (priority > PrioritizedNames::kFormerNamePriority) { // of its former addresses, nothing: they name no device
            rollup->fNames.Add (name, PrioritizedNames::kFormerNamePriority);
        }
    }
    if (rollup->fUserOverrides and rollup->fUserOverrides->fName) {
        rollup->fNames.Add (*rollup->fUserOverrides->fName, 500);
    }
}

void RolledUpDevices::RecomputeAll_ (DBAccess::Mgr* dbAccessMgr)
{
    RequireNotNull (dbAccessMgr);
    fRolledUpDevices.clear ();
    fRaw2RollupIDMap_.clear ();
    fNamesSeen_.clear ();
    for (const auto& di : fRawDevices_) {
        if (MergeIn_ (dbAccessMgr, di) == PassFailType_::eFail) {
            Assert (false); //nyi - or maybe just bug since we have mapping so device goes into two different rollups?
        }
    }
}

auto RolledUpDevices::MapAggregatedAttachments2Rollups_ (const Mapping<GUID, NetworkAttachmentInfo>& nats) const -> Mapping<GUID, NetworkAttachmentInfo>
{
    Mapping<GUID, NetworkAttachmentInfo> result;
    for (const auto& ni : nats) {
        // A network the network rollup has not merged yet (discovered since it was computed) is left out: a later merge, with
        // a network rollup that has it, adds it (Device::Merge adds the attachments of both)
        if (optional<GUID> rollupNetID = fUseRolledUpNetworks.MapAggregatedID2ItsRollupID (ni.fKey)) {
            result.Add (*rollupNetID, ni.fValue);
        }
    }
    return result;
};

bool RolledUpDevices::ShouldRollup_ (const Device& exisingRolledUpDevice, const Device& d2PotentiallyMergeIn) const
{
    if ((exisingRolledUpDevice.fAggregatesReversibly and exisingRolledUpDevice.fAggregatesReversibly->Contains (d2PotentiallyMergeIn.fID)) or
        (exisingRolledUpDevice.fAggregatesIrreversibly and exisingRolledUpDevice.fAggregatesIrreversibly->Contains (d2PotentiallyMergeIn.fID))) {
        // we retry the same 'discovered' devices repeatedly and re-roll them up.
        // mostly this is handled by having the same hardware addresses, but sometimes (like for main discovered device)
        // MAY not yet / always have network interface). And besides, this check cheaper/faster probably.
        return true;
    }
    // very rough first draft. Later add database stored 'exceptions' and/or rules tables to augment this logic
    Set<String> existingRollupHWAddresses             = exisingRolledUpDevice.GetHardwareAddresses ();
    Set<String> d2PotentiallyMergeInHardwareAddresses = d2PotentiallyMergeIn.GetHardwareAddresses ();
    if (Set<String>::Intersects (existingRollupHWAddresses, d2PotentiallyMergeInHardwareAddresses)) {
        return true;
    }
    if (auto anchor = fAnchors_.Lookup (exisingRolledUpDevice.fID)) {
        if (anchor->fHardwareAddresses.Intersects (d2PotentiallyMergeInHardwareAddresses)) {
            return true;
        }
    }
    if (auto userSettings = exisingRolledUpDevice.fUserOverrides) {
        if (userSettings->fAggregateDeviceHardwareAddresses) {
            if (userSettings->fAggregateDeviceHardwareAddresses->Intersects (d2PotentiallyMergeInHardwareAddresses)) {
                return true;
            }
        }
    }
    // If EITHER device has no hardware addresses, there is little to identify it, so roll it up with anything with the same IP address, by default
    if (existingRollupHWAddresses.empty () or d2PotentiallyMergeInHardwareAddresses.empty ()) {
        // then fold together if they have the same IP Addresses
        // return d1.GetInternetAddresses () == d2.GetInternetAddresses ();
        return Set<InternetAddress>::Intersects (exisingRolledUpDevice.GetInternetAddresses (), d2PotentiallyMergeIn.GetInternetAddresses ());
    }
    // unclear if above test should be if EITHER set is empty, maybe then do if timeframes very close?
    return false;
}
