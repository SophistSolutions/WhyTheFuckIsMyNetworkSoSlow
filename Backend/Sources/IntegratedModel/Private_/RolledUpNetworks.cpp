/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <atomic>

#include "Stroika/Foundation/Cache/TimedCache.h"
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

#include "RolledUpNetworks.h"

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

using WebServices::Model::Device;
using WebServices::Model::DeviceCollection;
using WebServices::Model::Network;
using WebServices::Model::NetworkAttachmentInfo;
using WebServices::Model::NetworkCollection;
using WebServices::Model::NetworkInterface;
using WebServices::Model::NetworkInterfaceCollection;

using IntegratedModel::Private_::RolledUpNetworks;
using IntegratedModel::Private_::DBAccess::GetInterfaceKind;
using IntegratedModel::Private_::DBAccess::InterfaceKind;
using IntegratedModel::Private_::DBAccess::NetworkAnchor;
using IntegratedModel::Private_::DBAccess::NetworkIdentity;

namespace {
    // Counts InvalidateCache calls - changes of user settings: a cache fill recomputes a rollup whose fUserSettingsGeneration_
    // differs, so InvalidateCache itself is cheap and takes no lock
    atomic<unsigned int> sUserSettingsGeneration_{0};

    // fStarterRollups_: an empty rollup for each anchor and each user-settings record, with its ID and user settings
    NetworkCollection MakeStarterRollups_ (const Mapping<GUID, NetworkAnchor>& anchors, const Mapping<GUID, Network::UserOverridesType>& userOverrides)
    {
        Set<GUID> ids{anchors.Keys ()};
        ids += userOverrides.Keys ();
        return ids.Map<NetworkCollection> ([&] (const GUID& id) {
            Network nw;
            nw.fID            = id;
            nw.fUserOverrides = userOverrides.Lookup (id);
            if (nw.fUserOverrides and nw.fUserOverrides->fName) {
                nw.fNames.Add (*nw.fUserOverrides->fName, 500);
            }
            return nw;
        });
    }

    // fMergedInto_: each network the user merged into another (its fAggregateNetworks), to that other
    Mapping<GUID, GUID> GetMergedInto_ (const Mapping<GUID, Network::UserOverridesType>& userOverrides)
    {
        Mapping<GUID, GUID> result;
        for (const KeyValuePair<GUID, Network::UserOverridesType>& i : userOverrides) {
            if (i.fValue.fAggregateNetworks) {
                for (const GUID& merged : *i.fValue.fAggregateNetworks) {
                    result.Add (merged, i.fKey);
                }
            }
        }
        return result;
    }

    Mapping<GUID, NetworkIdentity> GetAnchorIdentities_ (const Mapping<GUID, NetworkAnchor>& anchors)
    {
        return anchors.Map<Mapping<GUID, NetworkIdentity>> (
            [] (const KeyValuePair<GUID, NetworkAnchor>& i) { return KeyValuePair<GUID, NetworkIdentity>{i.fKey, i.fValue.fIdentity}; });
    }

    // A network seen through Ethernet or Wi-Fi, with a gateway whose hardware address is not known yet, is not rolled up
    // until it is (ARP takes a moment), or this long has passed - then the gateway's IP and the address range identify it
    // (Network::IdentifiedBy::eAddressRangeAndGateway)
    constexpr Time::DurationSeconds kWaitForGatewayHardwareAddress_{3min};

    // The link type of the interfaces a network was seen through picks the strong attribute that identifies it
    enum class LinkType_ {
        eUnknown,
        eEthernetOrWiFi,
        eHostInternal, // a docker bridge, a VM's host-only network, loopback
        eOther,        // a tunnel, PPP, cellular
    };
    LinkType_ GetLinkType_ (const Set<InterfaceKind>& kinds)
    {
        if (kinds.Contains (InterfaceKind::eEthernet) or kinds.Contains (InterfaceKind::eWiFi)) {
            return LinkType_::eEthernetOrWiFi;
        }
        if (kinds.Contains (InterfaceKind::eTunnel) or kinds.Contains (InterfaceKind::eOther)) {
            return LinkType_::eOther;
        }
        return kinds.empty () ? LinkType_::eUnknown : LinkType_::eHostInternal;
    }

    InternetAddress::AddressFamily GetAddressFamily_ (const InternetAddress& a)
    {
        return a.GetAddressFamily ();
    }
    InternetAddress::AddressFamily GetAddressFamily_ (const CIDR& c)
    {
        return c.GetBaseInternetAddress ().GetAddressFamily ();
    }

    // What of a and b to compare: of addresses, the IPv4 ones when both have some - an IPv6 prefix can change while the
    // IPv4 range stays - else all
    template <typename T>
    pair<Set<T>, Set<T>> Comparable_ (const Set<T>& a, const Set<T>& b)
    {
        if constexpr (same_as<T, CIDR> or same_as<T, InternetAddress>) {
            auto v4 = [] (const Set<T>& s) {
                return Set<T>{s.Where ([] (const T& i) { return GetAddressFamily_ (i) == InternetAddress::AddressFamily::V4; })};
            };
            Set<T> a4 = v4 (a);
            Set<T> b4 = v4 (b);
            if (not a4.empty () and not b4.empty ()) {
                return {a4, b4};
            }
        }
        return {a, b};
    }
    // Known on both sides, with nothing in common
    template <typename T>
    bool Differ_ (const Set<T>& a, const Set<T>& b)
    {
        auto [ca, cb] = Comparable_ (a, b);
        return not ca.empty () and not cb.empty () and not ca.Intersects (cb);
    }
    template <typename T>
    bool Share_ (const Set<T>& a, const Set<T>& b)
    {
        auto [ca, cb] = Comparable_ (a, b);
        return ca.Intersects (cb);
    }

    // The strong attribute (Documentation/Design.md's Matching rules) of a network with this identity: the link type of the
    // interfaces it was seen through picks it
    Network::IdentifiedBy GetIdentifiedBy_ (const NetworkIdentity& identity)
    {
        LinkType_ linkType = GetLinkType_ (identity.fInterfaceTypes);
        if (linkType == LinkType_::eHostInternal) {
            return Network::IdentifiedBy::eInterface; // all that is seen through one host-internal interface is one network
        }
        if (identity.fGateways.empty ()) {
            return Network::IdentifiedBy::eAddressRangeAndInterface; // no gateway at all: Hyper-V, WSL, a direct link
        }
        if (linkType == LinkType_::eOther) {
            return Network::IdentifiedBy::eAddressRangeGatewayAndInterface; // no gateway hardware address to see
        }
        if (not identity.fGatewayHardwareAddresses.empty ()) {
            return Network::IdentifiedBy::eGatewayHardwareAddress;
        }
        return Network::IdentifiedBy::eAddressRangeAndGateway; // a gateway that never answered ARP
    }

    /*
     *  Documentation/Design.md's Matching rules: nullopt if a network seen with identity sighting is not the rollup with
     *  identity rollup; else how many attributes they share - of the rollups it matches, it goes in the one sharing most.
     */
    optional<unsigned int> Match_ (const NetworkIdentity& rollup, const NetworkIdentity& sighting)
    {
        LinkType_ linkType       = GetLinkType_ (sighting.fInterfaceTypes);
        LinkType_ rollupLinkType = GetLinkType_ (rollup.fInterfaceTypes);
        bool      interfaces     = Share_ (rollup.fInterfaces, sighting.fInterfaces);
        // 1. no attribute known on both sides differs - but for a host-internal network only the link type: all that is
        //    seen through one host-internal interface is one network, whatever its addresses. And seen through the same
        //    interface, the link type is the same, whatever was stored (RolledUpNetworkInterfaces.cpp's Match_ says why
        //    a stored one can be wrong).
        if ((not interfaces and linkType != LinkType_::eUnknown and rollupLinkType != LinkType_::eUnknown and linkType != rollupLinkType) or
            (linkType != LinkType_::eHostInternal and
             (Differ_ (rollup.fAddressRanges, sighting.fAddressRanges) or Differ_ (rollup.fGateways, sighting.fGateways) or
              Differ_ (rollup.fGatewayHardwareAddresses, sighting.fGatewayHardwareAddresses) or
              Differ_ (rollup.fExternalAddresses, sighting.fExternalAddresses)))) {
            return nullopt;
        }
        bool ranges          = Share_ (rollup.fAddressRanges, sighting.fAddressRanges);
        bool gateways        = Share_ (rollup.fGateways, sighting.fGateways);
        bool gatewayHardware = Share_ (rollup.fGatewayHardwareAddresses, sighting.fGatewayHardwareAddresses);
        bool external        = Share_ (rollup.fExternalAddresses, sighting.fExternalAddresses);
        // 2. they share a strong attribute: the sighting's
        bool strong = [&] () {
            switch (GetIdentifiedBy_ (sighting)) {
                case Network::IdentifiedBy::eInterface:
                    return interfaces;
                case Network::IdentifiedBy::eAddressRangeAndInterface:
                    return ranges and interfaces;
                case Network::IdentifiedBy::eAddressRangeGatewayAndInterface:
                    return ranges and gateways and interfaces;
                case Network::IdentifiedBy::eGatewayHardwareAddress:
                    if (not rollup.fGatewayHardwareAddresses.empty ()) {
                        return gatewayHardware;
                    }
                    [[fallthrough]]; // a rollup with no gateway hardware address yet
                case Network::IdentifiedBy::eAddressRangeAndGateway:
                    return ranges and gateways; // and, by 1, the external address not differing
            }
            AssertNotReached ();
            return false;
        }();
        if (not strong) {
            return nullopt;
        }
        return static_cast<unsigned int> (ranges) + gateways + gatewayHardware + external + interfaces;
    }
}

/*
 ********************************************************************************
 ******************** IntegratedModel::Private_::RolledUpNetworks ***************
 ********************************************************************************
 */
RolledUpNetworks::RolledUpNetworks (DBAccess::Mgr* dbAccessMgr, const Iterable<Network>& nets2MergeIn,
                                    const Mapping<GUID, NetworkAnchor>& anchors, const Mapping<GUID, Network::UserOverridesType>& userOverrides,
                                    const RolledUpNetworkInterfaces& useNetworkInterfaceRollups)
    : fUseNetworkInterfaceRollups{useNetworkInterfaceRollups}
    , fAnchors_{anchors}
    , fStarterRollups_{MakeStarterRollups_ (anchors, userOverrides)}
    , fMergedInto_{GetMergedInto_ (userOverrides)}
    , fIdentities_{GetAnchorIdentities_ (anchors)}
{
    MergeIn (dbAccessMgr, nets2MergeIn);
}

void RolledUpNetworks::ResetAnchorsAndUserOverrides_ (DBAccess::Mgr* dbAccessMgr, const Mapping<GUID, NetworkAnchor>& anchors,
                                                      const Mapping<GUID, Network::UserOverridesType>& userOverrides)
{
    RequireNotNull (dbAccessMgr);
    fAnchors_        = anchors;
    fStarterRollups_ = MakeStarterRollups_ (anchors, userOverrides);
    fMergedInto_     = GetMergedInto_ (userOverrides);
    RecomputeAll_ (dbAccessMgr);
}

auto RolledUpNetworks::MapAggregatedID2ItsRollupID (const GUID& netID) const -> optional<GUID>
{
    return fMapAggregatedNetID2RollupID_.Lookup (netID);
}

GUID RolledUpNetworks::ResolveMergedID (const GUID& rollupID) const
{
    GUID      result = rollupID;
    Set<GUID> seen{result};
    while (optional<GUID> into = fMergedInto_.Lookup (result)) {
        if (seen.Contains (*into)) {
            break; // merges that form a cycle: stop where it closes
        }
        seen += *into;
        result = *into;
    }
    return result;
}

optional<Sequence<Network>> RolledUpNetworks::GetAggregatedNetworks (const GUID& rollupID) const
{
    optional<Network> rollup = fRolledUpNetworks_.Lookup (ResolveMergedID (rollupID));
    if (not rollup) {
        return nullopt;
    }
    Sequence<Network> result;
    for (const GUID& id : rollup->fAggregatesReversibly.value_or (Set<GUID>{})) {
        if (optional<Network> n = fRawNetworks_.Lookup (id)) {
            n->fAttachedInterfaces = fUseNetworkInterfaceRollups.MapAggregatedID2ItsRollupID (n->fAttachedInterfaces);
            result += *n;
        }
    }
    return result;
}

optional<GUID> RolledUpNetworks::FindMeasuredNetworkID (const WebServices::Model::Measurements::Series& series) const
{
    // the network as the series saw it, unaggregated - as one merged in is - seen through the interfaces with the IDs it names
    Network seenAs;
    seenAs.fNetworkAddresses         = series.fNetworkAddresses;
    seenAs.fGateways                 = series.fGateways;
    seenAs.fGatewayHardwareAddresses = series.fGatewayHardwareAddresses;
    for (const NetworkInterface& i : fUseNetworkInterfaceRollups.GetRawNetworkInterfaces ()) {
        if (series.fInterfaces.Contains (i.fInternalInterfaceID)) {
            seenAs.fAttachedInterfaces += i.fID;
        }
    }
    if (seenAs.fNetworkAddresses.empty () and seenAs.fGateways.empty () and seenAs.fAttachedInterfaces.empty ()) {
        return nullopt;
    }
    if (optional<Network> rollup = FindRollup_ (seenAs, GetIdentity_ (seenAs))) {
        return GetMergeTarget_ (*rollup).fID;
    }
    return nullopt;
}

Network RolledUpNetworks::GetMergeTarget_ (const Network& rollup) const
{
    GUID targetID = ResolveMergedID (rollup.fID);
    return targetID == rollup.fID ? rollup : GetRollupOrStarter_ (targetID);
}

Network RolledUpNetworks::GetRollupOrStarter_ (const GUID& mergeTargetID) const
{
    if (optional<Network> target = fRolledUpNetworks_.Lookup (mergeTargetID)) {
        return *target;
    }
    return Memory::ValueOf (fStarterRollups_.Lookup (mergeTargetID)); // its user settings name the merge, so it has a starter rollup
}

void RolledUpNetworks::MergeIn (DBAccess::Mgr* dbAccessMgr, const Iterable<Network>& nets2MergeIn)
{
    fRawNetworks_ += nets2MergeIn;
    bool anyFailed = false;
    for (const Network& n : nets2MergeIn) {
        if (MergeIn_ (dbAccessMgr, n) == PassFailType_::eFail) {
            anyFailed = true;
            break;
        }
    }
    if (anyFailed) {
        RecomputeAll_ (dbAccessMgr);
    }
}

RolledUpNetworks RolledUpNetworks::GetCached (DBAccess::Mgr* dbAccessMgr, Time::DurationSeconds allowedStaleness)
{
    RequireNotNull (dbAccessMgr);
    Debug::TraceContextBumper ctx{Stroika_Foundation_Debug_OptionalizeTraceArgs ("...RolledUpNetworks::GetCached")};
    Debug::TimingTrace        ttrc{L"RolledUpNetworks::GetCached", 1s};
    // SynchronizedCallerStalenessCache object just assures one rollup RUNS internally at a time, and
    // that two calls in rapid succession, the second call re-uses the previous value
    static Cache::SynchronizedTimedCache<void, RolledUpNetworks> sCache_;
    // Disable fHoldWriteLockDuringCacheFill due to https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/23
    // See also
    //      https://stroika.atlassian.net/browse/STK-906 - possible enhancement to this configuration to work better avoiding
    //      See https://stroika.atlassian.net/browse/STK-907 - about needing some new mechanism in Stroika for deadlock detection/avoidance.
    // sCache_.fHoldWriteLockDuringCacheFill = true; // so only one call to filler lambda at a time
    // NOW testable with TRAITS on TimedCache!!! --LGP 2026-03-27
    // BUT because of DEADLOCK issue noted below - probably should explicitly set to FALSE (already defaults to false) --LGP 2026-03-27
    auto cacheFiller = [allowedStaleness, dbAccessMgr] () -> RolledUpNetworks {
        /*
         *  DEADLOCK NOTE
         *      Since this can be called while rolling up DEVICES, its important that this code not call anything involving device rollup since
         *      that could trigger a deadlock.
         */
        Debug::TraceContextBumper ctx{Stroika_Foundation_Debug_OptionalizeTraceArgs ("...RolledUpNetworks::GetCached...cachefiller")};
        Debug::TimingTrace        ttrc{"RolledUpNetworks::GetCached...cachefiller", 1s};

        // Start with the existing rolled up objects
        // and merge in any more recent discovery changes
        unsigned int     userSettingsGeneration = sUserSettingsGeneration_; // read before the user settings it vouches for
        RolledUpNetworks result                 = [allowedStaleness, dbAccessMgr, userSettingsGeneration] () {
            auto rolledUpNetworkInterfacess = RolledUpNetworkInterfaces::GetCached (dbAccessMgr, allowedStaleness * 3.0); // longer allowedStaleness cuz we dont care much about this and the parts
            // we look at really dont change
            auto lk = sRolledUpNetworks_.cget ();
            if (lk.cref () == nullopt) {
                // first time through, so load from database lazily
                dbAccessMgr->CheckDatabaseLoadCompleted ();
                RolledUpNetworks initialDBNetworks{dbAccessMgr, DBAccess::GetSnapshotObjects (dbAccessMgr->GetNetworkSnapshots ()),
                                                   dbAccessMgr->GetNetworkAnchors (), dbAccessMgr->GetNetworkUserSettings (), rolledUpNetworkInterfacess};
                initialDBNetworks.fUserSettingsGeneration_ = userSettingsGeneration;
                return initialDBNetworks;
            }
            else {
                // the stored rollup holds the interface rollup of its first fill: give it the current one, or a network's
                // interfaces seen since then would not map to their rollups
                RolledUpNetworks r            = *lk.cref ();
                r.fUseNetworkInterfaceRollups = rolledUpNetworkInterfacess;
                return r;
            }
        }();
        if (result.fUserSettingsGeneration_ != userSettingsGeneration) {
            result.ResetAnchorsAndUserOverrides_ (dbAccessMgr, dbAccessMgr->GetNetworkAnchors (), dbAccessMgr->GetNetworkUserSettings ());
            result.fUserSettingsGeneration_ = userSettingsGeneration;
        }
        result.MergeIn (dbAccessMgr, dbAccessMgr->GetCurrentNetworkSnapshots ());
        // save here so we can update rollup networks instead of creating anew each time; after an InvalidateCache while this ran,
        // its fUserSettingsGeneration_ is behind, so the next fill applies the new user settings
        sRolledUpNetworks_.store (result);
        return result;
    };
    // a cached rollup from before the last InvalidateCache (one that returned before this call) is recomputed - whatever
    // allowedStaleness says - so a GET after an edit shows it
    unsigned int     userSettingsGeneration = sUserSettingsGeneration_;
    RolledUpNetworks result                 = sCache_.LookupValue (allowedStaleness, cacheFiller);
    if (result.fUserSettingsGeneration_ < userSettingsGeneration) {
        result = cacheFiller ();
        sCache_.Add (result);
    }
    return result;
}

void RolledUpNetworks::InvalidateCache ()
{
    ++sUserSettingsGeneration_;
}

auto RolledUpNetworks::MergeIn_ (DBAccess::Mgr* dbAccessMgr, const Network& net2MergeIn) -> PassFailType_
{
    RequireNotNull (dbAccessMgr);
    // a network the interface rollup has no interface of yet - discovered since it was computed - waits for a later merge
    if (not net2MergeIn.fAttachedInterfaces.All (
            [this] (const GUID& i) { return fUseNetworkInterfaceRollups.MapAggregatedID2ItsRollupID (i).has_value (); })) {
        return PassFailType_::ePass;
    }
    NetworkIdentity sighting = GetIdentity_ (net2MergeIn);
    if (GetIdentifiedBy_ (sighting) == Network::IdentifiedBy::eAddressRangeAndGateway and not net2MergeIn.fSeen.empty () and
        net2MergeIn.fSeen.GetDistanceSpanned () < kWaitForGatewayHardwareAddress_ and
        net2MergeIn.fSeen.GetUpperBound () + kWaitForGatewayHardwareAddress_ > DateTime::Now ()) {
        return PassFailType_::ePass; // and one whose gateway's hardware address may yet arrive, too
    }
    if (optional<GUID> formerRollupID = fMapAggregatedNetID2RollupID_.Lookup (net2MergeIn.fID)) {
        // still in the rollup it was in before - the common case, directly or through a user's merge - or a change of its
        // attributes moved it: recompute all
        Network formerRollup = Memory::ValueOf (fRolledUpNetworks_.Lookup (*formerRollupID));
        bool stays = UserSettingsClaim_ (formerRollup, net2MergeIn) or Match_ (Memory::ValueOf (fIdentities_.Lookup (*formerRollupID)), sighting);
        if (not stays) {
            optional<Network> rollup = FindRollup_ (net2MergeIn, sighting);
            stays                    = rollup and GetMergeTarget_ (*rollup).fID == *formerRollupID;
        }
        if (stays) {
            AddUpdateIn_ (formerRollup, net2MergeIn, sighting);
            return PassFailType_::ePass;
        }
        return PassFailType_::eFail;
    }
    if (optional<Network> rollup = FindRollup_ (net2MergeIn, sighting)) {
        AddUpdateIn_ (GetMergeTarget_ (*rollup), net2MergeIn, sighting);
    }
    else {
        AddNewIn_ (dbAccessMgr, net2MergeIn, sighting);
    }
    return PassFailType_::ePass;
}

NetworkIdentity RolledUpNetworks::GetIdentity_ (const Network& net2MergeIn) const
{
    // net2MergeIn is unaggregated, and so are its fAttachedInterfaces
    return NetworkIdentity{
        .fAddressRanges            = net2MergeIn.fNetworkAddresses,
        .fGateways                 = net2MergeIn.fGateways,
        .fGatewayHardwareAddresses = net2MergeIn.fGatewayHardwareAddresses,
        .fExternalAddresses        = net2MergeIn.fExternalAddresses.value_or (Set<InternetAddress>{}),
        .fInterfaces               = fUseNetworkInterfaceRollups.MapAggregatedID2ItsRollupID (net2MergeIn.fAttachedInterfaces),
        .fInterfaceTypes           = fUseNetworkInterfaceRollups.GetRawNetworkInterfaces (net2MergeIn.fAttachedInterfaces)
                                         .Map<Set<InterfaceKind>> ([] (const NetworkInterface& i) { return GetInterfaceKind (i); }),
    };
}

auto RolledUpNetworks::FindRollup_ (const Network& net2MergeIn, const NetworkIdentity& sighting) const -> optional<Network>
{
    // the rolled up networks, then the starter rollups none has rolled into yet
    auto forEachRollup = [this] (const function<void (const Network&)>& f) {
        fRolledUpNetworks_.Apply (f);
        fStarterRollups_.Apply ([&] (const Network& s) {
            if (not fRolledUpNetworks_.Contains (s.fID)) {
                f (s);
            }
        });
    };
    // user settings beat the automatic rules
    optional<Network> result;
    forEachRollup ([&] (const Network& r) {
        if (not result and UserSettingsClaim_ (r, net2MergeIn)) {
            result = r;
        }
    });
    if (result) {
        return result;
    }
    // else the rollup the Matching rules give most in common with it; on a tie, the one with the oldest anchor
    unsigned int bestScore{};
    auto         createdAt = [this] (const GUID& rollupID) {
        optional<NetworkAnchor> a = fAnchors_.Lookup (rollupID);
        return a ? a->fCreatedAt : DateTime::kMax;
    };
    forEachRollup ([&] (const Network& r) {
        if (optional<unsigned int> score = Match_ (fIdentities_.LookupValue (r.fID), sighting)) {
            if (not result or *score > bestScore or (*score == bestScore and createdAt (r.fID) < createdAt (result->fID))) {
                result    = r;
                bestScore = *score;
            }
        }
    });
    return result;
}

bool RolledUpNetworks::SeenOnlyThrough_ (const Network& net2MergeIn, const Set<GUID>& interfaceRollupIDs) const
{
    // net2MergeIn is unaggregated, and so are its fAttachedInterfaces
    Set<GUID> seenThrough = fUseNetworkInterfaceRollups.MapAggregatedID2ItsRollupID (net2MergeIn.fAttachedInterfaces);
    return not seenThrough.empty () and interfaceRollupIDs.ContainsAll (seenThrough);
}

bool RolledUpNetworks::UserSettingsClaim_ (const Network& targetRollup, const Network& net2MergeIn) const
{
    // (fAggregateNetworks names rolled up networks, not net2MergeIn: GetMergeTarget_ follows it)
    if (auto riu = targetRollup.fUserOverrides) {
        if (riu->fAggregateGatewayHardwareAddresses and riu->fAggregateGatewayHardwareAddresses->Intersects (net2MergeIn.fGatewayHardwareAddresses)) {
            return true;
        }
        if (riu->fAggregateNetworkInterfaces and SeenOnlyThrough_ (net2MergeIn, *riu->fAggregateNetworkInterfaces)) {
            return true;
        }
    }
    return false;
}

void RolledUpNetworks::AddUpdateIn_ (const Network& addNet2MergeFromThisRollup, const Network& net2MergeIn, const NetworkIdentity& sighting)
{
    Network newRolledUpNetwork = Network::Rollup (addNet2MergeFromThisRollup, net2MergeIn);
    newRolledUpNetwork.fAttachedInterfaces += sighting.fInterfaces;
    NetworkIdentity identity = fIdentities_.LookupValue (newRolledUpNetwork.fID);
    identity += sighting; // so a value one network lacks is filled in from another
    newRolledUpNetwork.fIdentifiedBy = GetIdentifiedBy_ (identity);
    fRolledUpNetworks_.Add (newRolledUpNetwork);
    fMapAggregatedNetID2RollupID_.Add (net2MergeIn.fID, newRolledUpNetwork.fID);
    fIdentities_.Add (newRolledUpNetwork.fID, identity);
}

void RolledUpNetworks::AddNewIn_ (DBAccess::Mgr* dbAccessMgr, const Network& net2MergeIn, const NetworkIdentity& sighting)
{
    RequireNotNull (dbAccessMgr);
    NetworkAnchor anchor = dbAccessMgr->FindOrCreateNetworkAnchor (sighting);
    fAnchors_.Add (anchor.fID, anchor);
    if (GUID targetID = ResolveMergedID (anchor.fID); targetID != anchor.fID) {
        // an anchor found, not made, whose network the user merged into another
        AddUpdateIn_ (GetRollupOrStarter_ (targetID), net2MergeIn, sighting);
        return;
    }
    if (optional<Network> anchorsRollup = fRolledUpNetworks_.Lookup (anchor.fID)) {
        // an anchor with exactly this identity has a rollup here already - one the Matching rules cannot match (with no
        // strong attribute to share): this network is in it
        AddUpdateIn_ (*anchorsRollup, net2MergeIn, sighting);
        return;
    }
    Network newRolledUpNetwork               = net2MergeIn;
    newRolledUpNetwork.fID                   = anchor.fID;
    newRolledUpNetwork.fAttachedInterfaces   = sighting.fInterfaces;
    newRolledUpNetwork.fAggregatesReversibly = Set<GUID>{net2MergeIn.fID};
    newRolledUpNetwork.fUserOverrides        = dbAccessMgr->LookupNetworkUserSettings (newRolledUpNetwork.fID);
    if (newRolledUpNetwork.fUserOverrides && newRolledUpNetwork.fUserOverrides->fName) {
        newRolledUpNetwork.fNames.Add (*newRolledUpNetwork.fUserOverrides->fName, 500);
    }
    NetworkIdentity identity = anchor.fIdentity;
    identity += sighting;
    newRolledUpNetwork.fIdentifiedBy = GetIdentifiedBy_ (identity);
    fRolledUpNetworks_.Add (newRolledUpNetwork);
    fMapAggregatedNetID2RollupID_.Add (net2MergeIn.fID, newRolledUpNetwork.fID);
    fIdentities_.Add (newRolledUpNetwork.fID, identity);
}

void RolledUpNetworks::RecomputeAll_ (DBAccess::Mgr* dbAccessMgr)
{
    Debug::TraceContextBumper ctx{"{}...RolledUpNetworks::RecomputeAll_"};
    RequireNotNull (dbAccessMgr);
    fRolledUpNetworks_.clear ();
    fMapAggregatedNetID2RollupID_.clear ();
    fIdentities_ = GetAnchorIdentities_ (fAnchors_);
    fRawNetworks_.Apply ([this, dbAccessMgr] ([[maybe_unused]] const Network& n) {
        [[maybe_unused]] PassFailType_ r = MergeIn_ (dbAccessMgr, n);
        Assert (r == PassFailType_::ePass); // none is in a rollup yet, so none can have moved out of one
    });
}