/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include "Stroika/Foundation/Cache/TimedCache.h"
#include "Stroika/Foundation/Characters/Number.h"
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

#include "FromDiscovery.h"

#include "RolledUpNetworkInterfaces.h"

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
using Stroika::Foundation::Time::DateTime;

using WebServices::Model::Device;
using WebServices::Model::DeviceCollection;
using WebServices::Model::Network;
using WebServices::Model::NetworkAttachmentInfo;
using WebServices::Model::NetworkCollection;
using WebServices::Model::NetworkInterface;
using WebServices::Model::NetworkInterfaceCollection;

using IntegratedModel::Private_::RolledUpNetworkInterfaces;
using IntegratedModel::Private_::DBAccess::GetInterfaceKind;
using IntegratedModel::Private_::DBAccess::InterfaceKind;
using IntegratedModel::Private_::DBAccess::NetworkInterfaceAnchor;
using IntegratedModel::Private_::DBAccess::NetworkInterfaceIdentity;

namespace {
    Mapping<GUID, NetworkInterfaceIdentity> GetAnchorIdentities_ (const Mapping<GUID, NetworkInterfaceAnchor>& anchors)
    {
        return anchors.Map<Mapping<GUID, NetworkInterfaceIdentity>> ([] (const KeyValuePair<GUID, NetworkInterfaceAnchor>& i) {
            return KeyValuePair<GUID, NetworkInterfaceIdentity>{i.fKey, i.fValue.fIdentity};
        });
    }

    // hardwareAddress, if its manufacturer assigned it: not all zeros, and the "locally administered" bit (0x02 of the first
    // byte) clear - software sets that bit on an address it chooses (docker, a VM, Wi-Fi's random addresses), and may
    // choose another next time
    optional<String> GetBurnedInHardwareAddress_ (const optional<String>& hardwareAddress)
    {
        if (not hardwareAddress or hardwareAddress->size () < 2 or
            hardwareAddress->All ([] (Character c) { return c == '0' or c == ':' or c == '-'; })) {
            return nullopt;
        }
        if (Characters::Number::ParseQuietly<unsigned int> (hardwareAddress->SubString (0, 2), {.fRadix = 16}).value_or (0) & 0x02) {
            return nullopt;
        }
        return hardwareAddress;
    }

    /*
     *  A host-internal interface (a Hyper-V or VM switch's, loopback) is identified by its name, not the ID its operating
     *  system gives it, and its hardware address is software's: Windows recreates a Hyper-V switch's adapter (at a restart,
     *  say) with a new ID and a new hardware address - from Microsoft's block, so not marked locally administered - and
     *  names the adapter for its switch.
     */
    NetworkInterfaceIdentity GetIdentity_ (const NetworkInterface& n)
    {
        optional<InterfaceKind> kind = GetInterfaceKind (n);
        if ((kind == InterfaceKind::eHostInternal or kind == InterfaceKind::eLoopback) and not n.fFriendlyName.empty ()) {
            return NetworkInterfaceIdentity{.fPlatformInterfaceID = n.fInternalInterfaceID, .fType = kind, .fHostInternalName = n.fFriendlyName};
        }
        return NetworkInterfaceIdentity{.fPlatformInterfaceID     = n.fInternalInterfaceID,
                                        .fType                    = kind,
                                        .fBurnedInHardwareAddress = GetBurnedInHardwareAddress_ (n.fHardwareAddress)};
    }

    /*
     *  Documentation/Design.md's Matching rules for a network interface: nullopt if one seen with identity sighting is not
     *  the rollup with identity rollup - a type or burned-in hardware address known on both sides that differs, or another
     *  strong attribute (a host-internal interface's name, any other's ID from its operating system); else how many
     *  attributes they share - of the rollups it matches, it goes in the one sharing most.
     *
     *  A rollup's type Ethernet differs from no other: Stroika v3.0d25 reported nearly every Linux and macOS interface as
     *  Ethernet (docker0, a VPN's, Linux's Wi-Fi), and rollups were stored with that type, and with no host-internal name.
     *  So it counts as a type they share, too: where a rollup with the right type has been stored as well, the two tie, and
     *  the older - which any user settings were made for - is the one.
     */
    optional<unsigned int> Match_ (const NetworkInterfaceIdentity& rollup, const NetworkInterfaceIdentity& sighting)
    {
        bool sameType = rollup.fType and sighting.fType and (rollup.fType == sighting.fType or rollup.fType == InterfaceKind::eEthernet);
        if ((rollup.fType and sighting.fType and not sameType) or (rollup.fBurnedInHardwareAddress and sighting.fBurnedInHardwareAddress and
                                                                   *rollup.fBurnedInHardwareAddress != *sighting.fBurnedInHardwareAddress)) {
            return nullopt;
        }
        if (sighting.fHostInternalName and rollup.fHostInternalName ? rollup.fHostInternalName != sighting.fHostInternalName
                                                                    : rollup.fPlatformInterfaceID != sighting.fPlatformInterfaceID) {
            return nullopt;
        }
        return 1u + static_cast<unsigned int> (sameType) +
               static_cast<unsigned int> (rollup.fBurnedInHardwareAddress and rollup.fBurnedInHardwareAddress == sighting.fBurnedInHardwareAddress);
    }
}

/*
 ********************************************************************************
 ************** IntegratedModel::Private_::RolledUpNetworkInterfaces ************
 ********************************************************************************
 */
RolledUpNetworkInterfaces::RolledUpNetworkInterfaces (DBAccess::Mgr* dbAccessMgr, const Iterable<Device>& devices,
                                                      const Iterable<NetworkInterface>&            nets2MergeIn,
                                                      const Mapping<GUID, NetworkInterfaceAnchor>& anchors)
    : fAnchors_{anchors}
    , fIdentities_{GetAnchorIdentities_ (anchors)}
{
    // each interface's record is merged in whole, once or for each device naming it, so none can move out of its rollup
    auto mergeIn = [&] (const optional<GUID>& forDeviceID, const NetworkInterface& ni) {
        [[maybe_unused]] PassFailType_ r = MergeIn_ (dbAccessMgr, forDeviceID, ni);
        Assert (r == PassFailType_::ePass);
    };
    Set<GUID>                  netIDs2Add = nets2MergeIn.Map<Set<GUID>> ([] (const auto& i) { return i.fID; });
    Set<GUID>                  netsAdded;
    NetworkInterfaceCollection nets2MergeInCollected{nets2MergeIn};
    for (const Device& d : devices) {
        if (d.fAttachedNetworkInterfaces) {
            d.fAttachedNetworkInterfaces->Apply ([&] (const GUID& netInterfaceID) {
                // the database stores devices and interfaces separately, so a stored device can name an interface it has no snapshot of
                if (optional<NetworkInterface> ni = nets2MergeInCollected.Lookup (netInterfaceID)) {
                    netsAdded.Add (netInterfaceID);
                    mergeIn (d.fID, *ni);
                }
                else {
                    Logger::sThe.Log (Logger::eWarning, "Device {} names network interface {}, which the database has no snapshot of: ignored"_f,
                                      d.fID, netInterfaceID);
                }
            });
        }
    }
    // https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/80 - could avoid this maybe??? and the bookkeeping above to compute this list...
    DbgTrace ("orphaned interface cnt {}"_f, (netIDs2Add - netsAdded).size ()); // We (temporarily) store network interfaces not associated with any device - if they are not interesting.
                                                                                // OR, could come from just bad data in database
    // Either way, just track them, and don't worry for now --LGP 2022-12-03
    for (const GUID& netInterfaceWithoutDevice : (netIDs2Add - netsAdded)) {
        mergeIn (nullopt, Memory::ValueOf (nets2MergeInCollected.Lookup (netInterfaceWithoutDevice)));
    }
}

nonvirtual Set<GUID> RolledUpNetworkInterfaces::GetConcreteIDsForRollup (const GUID& rollupID) const
{
    Set<GUID>        result;
    NetworkInterface rolledUpNI = Memory::ValueOf (fRolledUpNetworkInterfaces_.Lookup (rollupID));
    if (rolledUpNI.fAggregatesReversibly) {
        result = *rolledUpNI.fAggregatesReversibly;
    }
    if (rolledUpNI.fAggregatesIrreversibly) {
        result += *rolledUpNI.fAggregatesIrreversibly;
    }
    return result;
}

optional<Set<GUID>> RolledUpNetworkInterfaces::GetAttachedToDeviceIDs (const GUID& aggregatedNetworkInterfaceID) const
{
    Set<GUID> r{fAssociateAggregatedNetInterface2OwningDeviceID_.Lookup (aggregatedNetworkInterfaceID)};
    if (r.empty ()) {
        return nullopt;
    }
    return r;
}

NetworkInterfaceCollection RolledUpNetworkInterfaces::GetConcreteNeworkInterfaces (const Set<GUID>& concreteIDs) const
{
    Require (Set<GUID>{fRawNetworkInterfaces_.Keys ()}.ContainsAll (concreteIDs));
    return fRawNetworkInterfaces_.Where ([&concreteIDs] (const auto& i) { return concreteIDs.Contains (i.fID); });
}

RolledUpNetworkInterfaces RolledUpNetworkInterfaces::GetCached (DBAccess::Mgr* dbAccessMgr, Time::DurationSeconds allowedStaleness)
{
    RequireNotNull (dbAccessMgr);
    Debug::TraceContextBumper ctx{Stroika_Foundation_Debug_OptionalizeTraceArgs (L"...RolledUpNetworkInterfaces::GetCached")};
    Debug::TimingTrace        ttrc{L"RolledUpNetworkInterfaces::GetCached", 1s};
    // SynchronizedTimedCache object just assures one rollup RUNS internally at a time, and
    // that two calls in rapid succession, the second call re-uses the previous value
    static Cache::SynchronizedTimedCache<void, RolledUpNetworkInterfaces> sCache_;
    // Disable fHoldWriteLockDuringCacheFill due to https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/23
    // See also
    //      https://stroika.atlassian.net/browse/STK-906 - possible enhancement to this configuration to work better avoiding
    //      See https://stroika.atlassian.net/browse/STK-907 - about needing some new mechanism in Stroika for deadlock detection/avoidance.
    // sCache_.fHoldWriteLockDuringCacheFill = true; // so only one call to filler lambda at a time
    // NOW testable with TRAITS on TimedCache!!! --LGP 2026-03-27
    // BUT because of DEADLOCK issue noted below - probably should explicitly set to FALSE (already defaults to false) --LGP 2026-03-27
    return sCache_.LookupValue (allowedStaleness, [dbAccessMgr] () -> RolledUpNetworkInterfaces {
        /*
         *  DEADLOCK NOTE
         *      Since this can be called while rolling up DEVICES, its important that this code not call anything involving device rollup since
         *      that could trigger a deadlock.
         *
         *      Just calls discovery layer code, and database.
         */
        Debug::TraceContextBumper ctx{
            Stroika_Foundation_Debug_OptionalizeTraceArgs ("...RolledUpNetworkInterfaces::GetCached...cachefiller")};
        Debug::TimingTrace ttrc{"RolledUpNetworkInterfaces::GetCached...cachefiller", 1s};

        // Start with the existing rolled up objects
        // and merge in any more recent discovery changes
        RolledUpNetworkInterfaces result = [dbAccessMgr] () {
            auto lk = sRolledUpNetworksInterfaces_.cget ();
            if (lk.cref () == nullopt) {
                // INITIALIZE first time from DB
                dbAccessMgr->CheckDatabaseLoadCompleted ();
                RolledUpNetworkInterfaces rollup = RolledUpNetworkInterfaces{
                    dbAccessMgr, DBAccess::GetSnapshotObjects (dbAccessMgr->GetDeviceSnapshots ()),
                    DBAccess::GetSnapshotObjects (dbAccessMgr->GetNetworkInterfaceSnapshots ()), dbAccessMgr->GetNetworkInterfaceAnchors ()};
                // handle orphaned network interfaces
                {
                    auto orphanedRawInterfaces =
                        rollup.GetRawNetworkInterfaces ().Where ([&] (auto ni) { return rollup.GetAttachedToDeviceIDs (ni.fID) == nullopt; });
                    if (not orphanedRawInterfaces.empty ()) {
                        DbgTrace ("Found: orphanedRawInterfaces={}"_f, orphanedRawInterfaces);
                        // https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/80
                        // remove from DB, and re-run...
                        // AND/OR see if found in NETWORK objects...
                        // We (temporarily) store network interfaces not associated with any device - if they are not interesting.
                        // OR, could come from just bad data in database
                        // Either way, just track them, and don't worry for now --LGP 2022-12-03
                        // Find a better place/process to handle this, but not important...
                        // NOTE - we OMIT
                    }
                }
                return rollup;
            }
            else {
                return *lk.cref ();
            }
        }();
        optional<GUID>             myDeviceID = FromDiscovery::GetMyDeviceID ();
        Sequence<NetworkInterface> current    = dbAccessMgr->GetCurrentNetworkInterfaceSnapshots ();
        result.MergeIn_ (dbAccessMgr, myDeviceID ? dbAccessMgr->GetCurrentDeviceSnapshotID (*myDeviceID) : nullopt, current);
        result.SetStatus_ (current);
        sRolledUpNetworksInterfaces_.store (result); // save here so we can update rollup networks instead of creating anew each time
        return result;
    });
}

void RolledUpNetworkInterfaces::MergeIn_ (DBAccess::Mgr* dbAccessMgr, const optional<GUID>& forDeviceID, const Iterable<NetworkInterface>& netInterfaces2MergeIn)
{
    bool anyFailed = false;
    for (const NetworkInterface& n : netInterfaces2MergeIn) {
        if (MergeIn_ (dbAccessMgr, forDeviceID, n) == PassFailType_::eFail) {
            anyFailed = true;
        }
    }
    if (anyFailed) {
        RecomputeAll_ (dbAccessMgr);
    }
}

auto RolledUpNetworkInterfaces::MergeIn_ (DBAccess::Mgr* dbAccessMgr, const optional<GUID>& forDeviceID, const NetworkInterface& net2MergeIn) -> PassFailType_
{
    // a snapshot keeps its ID while its key stays the same, and is replaced as its other values change
    fRawNetworkInterfaces_ += net2MergeIn;
    // each fill merges this device's interfaces in again: an Association keeps each pair added
    if (forDeviceID and not fAssociateAggregatedNetInterface2OwningDeviceID_.Lookup (net2MergeIn.fID).Contains (*forDeviceID)) {
        fAssociateAggregatedNetInterface2OwningDeviceID_.Add (net2MergeIn.fID, *forDeviceID);
    }
    return RollIn_ (dbAccessMgr, net2MergeIn);
}

auto RolledUpNetworkInterfaces::RollIn_ (DBAccess::Mgr* dbAccessMgr, const NetworkInterface& net2MergeIn) -> PassFailType_
{
    RequireNotNull (dbAccessMgr);
    NetworkInterfaceIdentity sighting = GetIdentity_ (net2MergeIn);
    if (optional<GUID> formerRollupID = fMapAggregatedNetInterfaceID2RollupID_.Lookup (net2MergeIn.fID)) {
        // still in the rollup it was in before - the common case - or a change of its attributes moved it: recompute all
        if (not Match_ (fIdentities_.LookupValue (*formerRollupID), sighting)) {
            return PassFailType_::eFail;
        }
        AddIn_ (*formerRollupID, net2MergeIn, sighting);
        return PassFailType_::ePass;
    }
    optional<GUID> rollupID = FindRollup_ (sighting);
    if (not rollupID) {
        NetworkInterfaceAnchor anchor = dbAccessMgr->FindOrCreateNetworkInterfaceAnchor (sighting);
        if (not fAnchors_.ContainsKey (anchor.fID)) {
            fAnchors_.Add (anchor.fID, anchor);
            fIdentities_.Add (anchor.fID, anchor.fIdentity);
        }
        rollupID = anchor.fID;
    }
    AddIn_ (*rollupID, net2MergeIn, sighting);
    return PassFailType_::ePass;
}

optional<GUID> RolledUpNetworkInterfaces::FindRollup_ (const NetworkInterfaceIdentity& sighting) const
{
    optional<GUID> result;
    unsigned int   bestScore{};
    auto           createdAt = [this] (const GUID& rollupID) {
        optional<NetworkInterfaceAnchor> a = fAnchors_.Lookup (rollupID);
        return a ? a->fCreatedAt : DateTime::kMax;
    };
    for (const KeyValuePair<GUID, NetworkInterfaceIdentity>& i : fIdentities_) {
        if (optional<unsigned int> score = Match_ (i.fValue, sighting)) {
            if (not result or *score > bestScore or (*score == bestScore and createdAt (i.fKey) < createdAt (*result))) {
                result    = i.fKey;
                bestScore = *score;
            }
        }
    }
    return result;
}

void RolledUpNetworkInterfaces::AddIn_ (const GUID& rollupID, const NetworkInterface& net2MergeIn, const NetworkInterfaceIdentity& sighting)
{
    NetworkInterface rolledUpNetworkInterface = NetworkInterface::Rollup (fRolledUpNetworkInterfaces_.Lookup (rollupID), net2MergeIn);
    rolledUpNetworkInterface.fID              = rollupID;
    fRolledUpNetworkInterfaces_.Add (rolledUpNetworkInterface);
    fMapAggregatedNetInterfaceID2RollupID_.Add (net2MergeIn.fID, rollupID);
    NetworkInterfaceIdentity identity = fIdentities_.LookupValue (rollupID);
    identity += sighting; // so a value one interface lacks is filled in from another
    fIdentities_.Add (rollupID, identity);
}

void RolledUpNetworkInterfaces::SetStatus_ (const Iterable<NetworkInterface>& current)
{
    Set<GUID>                                    withCurrent; // the rollups with a member this machine has now
    Mapping<GUID, Set<NetworkInterface::Status>> reported;    // by rollup ID: the statuses its current members report
    for (const NetworkInterface& i : current) {
        if (optional<GUID> rollupID = fMapAggregatedNetInterfaceID2RollupID_.Lookup (i.fID)) {
            withCurrent += *rollupID;
            if (i.fStatus) {
                reported.Add (*rollupID, reported.LookupValue (*rollupID) + *i.fStatus);
            }
        }
    }
    NetworkInterfaceCollection rollups = fRolledUpNetworkInterfaces_;
    for (NetworkInterface r : rollups) {
        r.fStatus = withCurrent.Contains (r.fID) ? reported.Lookup (r.fID)
                                                 : optional<Set<NetworkInterface::Status>>{Set<NetworkInterface::Status>{}};
        fRolledUpNetworkInterfaces_.Add (r);
    }
}

void RolledUpNetworkInterfaces::RecomputeAll_ (DBAccess::Mgr* dbAccessMgr)
{
    Debug::TraceContextBumper ctx{"{}...RolledUpNetworkInterfaces::RecomputeAll_"};
    RequireNotNull (dbAccessMgr);
    fRolledUpNetworkInterfaces_.clear ();
    fMapAggregatedNetInterfaceID2RollupID_.clear ();
    fIdentities_ = GetAnchorIdentities_ (fAnchors_);
    fRawNetworkInterfaces_.Apply ([this, dbAccessMgr] ([[maybe_unused]] const NetworkInterface& n) {
        [[maybe_unused]] PassFailType_ r = RollIn_ (dbAccessMgr, n);
        Assert (r == PassFailType_::ePass); // none is in a rollup yet, so none can have moved out of one
    });
}
