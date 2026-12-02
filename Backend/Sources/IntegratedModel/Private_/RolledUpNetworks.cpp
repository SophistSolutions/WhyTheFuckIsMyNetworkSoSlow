/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2021.  All rights reserved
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
#include "../../Common/SynchronizedTimedCache.h"

#include "../../Discovery/Devices.h"
#include "../../Discovery/NetworkInterfaces.h"
#include "../../Discovery/Networks.h"

#include "FromDiscovery.h"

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
using IntegratedModel::Private_::DBAccess::NetworkAnchor;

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
{
    MergeIn (dbAccessMgr, nets2MergeIn);
}

void RolledUpNetworks::ResetAnchorsAndUserOverrides_ (DBAccess::Mgr* dbAccessMgr, const Mapping<GUID, NetworkAnchor>& anchors,
                                                      const Mapping<GUID, Network::UserOverridesType>& userOverrides)
{
    RequireNotNull (dbAccessMgr);
    fAnchors_        = anchors;
    fStarterRollups_ = MakeStarterRollups_ (anchors, userOverrides);
    RecomputeAll_ (dbAccessMgr);
}

auto RolledUpNetworks::MapAggregatedID2ItsRollupID (const GUID& netID) const -> optional<GUID>
{
    return fMapAggregatedNetID2RollupID_.Lookup (netID);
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
    static BackendApp::Common::SynchronizedTimedCache<void, RolledUpNetworks> sCache_;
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
                // @todo add more stuff here - empty preset rules from DB
                // merge two tables - ID to fingerprint and user settings tables and store those in this rollup early
                // maybe make CTOR for rolledupnetworks take in ital DB netwworks and rules, and have copyis CTOR taking orig networks and new rules?
                RolledUpNetworks initialDBNetworks{dbAccessMgr, dbAccessMgr->GetRawNetworks (), dbAccessMgr->GetNetworkAnchors (),
                                                   dbAccessMgr->GetNetworkUserSettings (), rolledUpNetworkInterfacess};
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
        result.MergeIn (dbAccessMgr, IntegratedModel::Private_::FromDiscovery::GetNetworks ());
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
    // @todo https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/75 - fix corner case
    Network::FingerprintType net2MergeInFingerprint      = net2MergeIn.GenerateFingerprintFromProperties ();
    const auto [oShouldRollIntoNet, shouldInvalidateAll] = ShouldRollupInto_ (net2MergeIn, net2MergeInFingerprint);
    if (shouldInvalidateAll == PassFailType_::ePass) {
        if (oShouldRollIntoNet) {
            // then we rollup to this same rollup network - very common case - so just re-rollup, and we are done
            AddUpdateIn_ (*oShouldRollIntoNet, net2MergeIn, net2MergeInFingerprint);
        }
        else {
            AddNewIn_ (dbAccessMgr, net2MergeIn, net2MergeInFingerprint);
        }
        return PassFailType_::ePass;
    }
    return PassFailType_::eFail;
}

auto RolledUpNetworks::ShouldRollupInto_ (const Network& net2MergeIn, const Network::FingerprintType& net2MergeInFingerprint)
    -> tuple<optional<Network>, PassFailType_>
{
    optional<GUID> formerRollupID = fMapFingerprint2RollupID.Lookup (net2MergeInFingerprint);
    if (formerRollupID) {
        auto alreadyRolledUpNetwork = Memory::ValueOf (fRolledUpNetworks_.Lookup (*formerRollupID)); // must be in list because we keep those in sync here in this class
        if (ShouldRollupInto_CheckIsCompatibleWithTarget_ (net2MergeIn, net2MergeInFingerprint, alreadyRolledUpNetwork)) {
            return make_tuple (alreadyRolledUpNetwork, PassFailType_::ePass);
        }
        return make_tuple (nullopt, PassFailType_::eFail); // rolled into a different one before, so have to recompute anyhow
    }
    // SEARCH FULL LIST of already rolled up networks to find the right network to roll into; then the starter rollups (which
    // it makes a rolled up network)
    auto isCompatible = [&] (const Network& r) {
        return ShouldRollupInto_CheckIsCompatibleWithTarget_ (net2MergeIn, net2MergeInFingerprint, r);
    };
    if (auto ri = fRolledUpNetworks_.First (isCompatible)) {
        return make_tuple (ri, PassFailType_::ePass);
    }
    if (auto si = fStarterRollups_.First (isCompatible)) {
        return make_tuple (si, PassFailType_::ePass);
    }
    return make_tuple (nullopt, PassFailType_::ePass); // a network matching none: MergeIn_ adds a new rollup for it
}

bool RolledUpNetworks::SeenOnlyThrough_ (const Network& net2MergeIn, const Network::UserOverridesType::NetworkInterfaceAggregateRule& interfaceRule) const
{
    // net2MergeIn is unaggregated, and so are its fAttachedInterfaces
    return fUseNetworkInterfaceRollups.GetRawNetworkInterfaces (net2MergeIn.fAttachedInterfaces).All ([&] (const NetworkInterface& i) {
        return i.fType == interfaceRule.fInterfaceType and i.GenerateFingerprintFromProperties () == interfaceRule.fFingerprint;
    });
}

bool RolledUpNetworks::ShouldRollupInto_CheckIsCompatibleWithTarget_ (const Network& net2MergeIn, const Network::FingerprintType& net2MergeInFingerprint,
                                                                      const Network& targetRollup) const
{
    if (auto anchor = fAnchors_.Lookup (targetRollup.fID)) {
        if (anchor->fFingerprint == net2MergeInFingerprint) {
            return true;
        }
        for (const auto& rule : anchor->fInternalInterfaces) {
            if (SeenOnlyThrough_ (net2MergeIn, rule)) {
                return true;
            }
        }
    }
    if (auto riu = targetRollup.fUserOverrides) {
        if (riu->fAggregateFingerprints and riu->fAggregateFingerprints->Contains (net2MergeInFingerprint)) {
            return true;
        }
        if (riu->fAggregateGatewayHardwareAddresses and riu->fAggregateGatewayHardwareAddresses->Intersects (net2MergeIn.fGatewayHardwareAddresses)) {
            return true;
        }
        if (riu->fAggregateNetworks and riu->fAggregateNetworks->Contains (net2MergeIn.fID)) {
            return true;
        }
        if (riu->fAggregateNetworkInterfacesMatching) {
            for (const auto& rule : *riu->fAggregateNetworkInterfacesMatching) {
                if (SeenOnlyThrough_ (net2MergeIn, rule)) {
                    return true;
                }
            }
        }
    }
    return false;
}

void RolledUpNetworks::AddUpdateIn_ (const Network& addNet2MergeFromThisRollup, const Network& net2MergeIn, const Network::FingerprintType& net2MergeInFingerprint)
{
    Assert (net2MergeIn.GenerateFingerprintFromProperties () == net2MergeInFingerprint); // provided to avoid cost of recompute
    Network newRolledUpNetwork = Network::Rollup (addNet2MergeFromThisRollup, net2MergeIn);
    newRolledUpNetwork.fAttachedInterfaces += fUseNetworkInterfaceRollups.MapAggregatedID2ItsRollupID (net2MergeIn.fAttachedInterfaces);
    Assert (addNet2MergeFromThisRollup.fAggregatesFingerprints == newRolledUpNetwork.fAggregatesFingerprints); // spot check - should be same...
    fRolledUpNetworks_.Add (newRolledUpNetwork);
    fMapAggregatedNetID2RollupID_.Add (net2MergeIn.fID, newRolledUpNetwork.fID);
    fMapFingerprint2RollupID.Add (net2MergeInFingerprint, newRolledUpNetwork.fID);
}

void RolledUpNetworks::AddNewIn_ (DBAccess::Mgr* dbAccessMgr, const Network& net2MergeIn, const Network::FingerprintType& net2MergeInFingerprint)
{
    RequireNotNull (dbAccessMgr);
    Assert (net2MergeIn.GenerateFingerprintFromProperties () == net2MergeInFingerprint); // provided to avoid cost of recompute
    Network newRolledUpNetwork                 = net2MergeIn;
    newRolledUpNetwork.fAttachedInterfaces     = fUseNetworkInterfaceRollups.MapAggregatedID2ItsRollupID (net2MergeIn.fAttachedInterfaces);
    newRolledUpNetwork.fAggregatesReversibly   = Set<GUID>{net2MergeIn.fID};
    newRolledUpNetwork.fAggregatesFingerprints = Set<Network::FingerprintType>{net2MergeInFingerprint};
    // @todo fix this code so each time through we UPDATE sDBAccessMgr_ with latest 'fingerprint' of each dynamic network
    NetworkAnchor anchor = dbAccessMgr->FindOrCreateNetworkAnchor (net2MergeIn);
    fAnchors_.Add (anchor.fID, anchor); // so the next network with this fingerprint rolls in here
    newRolledUpNetwork.fID = anchor.fID;
    if (fRolledUpNetworks_.Contains (newRolledUpNetwork.fID)) {
        // Should probably never happen, but since depends on data in database, program defensively

        // at this point we have a net2MergeIn that said 'no' to ShouldRollup to all existing networks we've rolled up before
        // and yet somehow, result contains a network that used our ID?
        auto shouldntRollUpButTookOurIDNet = Memory::ValueOf (fRolledUpNetworks_.Lookup (newRolledUpNetwork.fID));
        DbgTrace ("shouldntRollUpButTookOurIDNet={}"_f, shouldntRollUpButTookOurIDNet);
        DbgTrace (L"net2MergeIn={}"_f, net2MergeIn);
        //Assert (not ShouldRollup_ (shouldntRollUpButTookOurIDNet, net2MergeIn));
        Logger::sThe.Log (Logger::eWarning, "Got rollup network ID from cache that is already in use: {} (for external address {})"_f,
                          newRolledUpNetwork.fID, newRolledUpNetwork.fExternalAddresses);
        newRolledUpNetwork.fID = GUID::GenerateNew ();
    }
    newRolledUpNetwork.fUserOverrides = dbAccessMgr->LookupNetworkUserSettings (newRolledUpNetwork.fID);
    if (newRolledUpNetwork.fUserOverrides && newRolledUpNetwork.fUserOverrides->fName) {
        newRolledUpNetwork.fNames.Add (*newRolledUpNetwork.fUserOverrides->fName, 500);
    }
    fRolledUpNetworks_.Add (newRolledUpNetwork);
    fMapAggregatedNetID2RollupID_.Add (net2MergeIn.fID, newRolledUpNetwork.fID);

    // is this guarnateed unique?
    fMapFingerprint2RollupID.Add (net2MergeInFingerprint, newRolledUpNetwork.fID);
}

void RolledUpNetworks::RecomputeAll_ (DBAccess::Mgr* dbAccessMgr)
{
    Debug::TraceContextBumper ctx{"{}...RolledUpNetworks::RecomputeAll_"};
    RequireNotNull (dbAccessMgr);
    fRolledUpNetworks_.clear ();
    fMapAggregatedNetID2RollupID_.clear ();
    fMapFingerprint2RollupID.clear ();
    fRawNetworks_.Apply ([this, dbAccessMgr] (const Network& n) {
        if (MergeIn_ (dbAccessMgr, n) == PassFailType_::eFail) {
            AddNewIn_ (dbAccessMgr, n, n.GenerateFingerprintFromProperties ());
        }
    });
}