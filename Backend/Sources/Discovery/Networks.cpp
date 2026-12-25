/*
* Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
*/
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <algorithm>
#include <vector>

#include "Stroika/Foundation/Cache/Memoizer.h"
#include "Stroika/Foundation/Cache/TimedCache.h"
#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Common/StroikaVersion.h"
#include "Stroika/Foundation/Containers/Mapping.h"
#include "Stroika/Foundation/Containers/MultiSet.h"
#include "Stroika/Foundation/Cryptography/Digest/Algorithm/MD5.h"
#include "Stroika/Foundation/Cryptography/Format.h"
#include "Stroika/Foundation/DataExchange/Variant/JSON/Reader.h"
#include "Stroika/Foundation/Execution/IntervalTimer.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/Execution/WaitableEvent.h"
#include "Stroika/Foundation/IO/Network/Interface.h"
#include "Stroika/Foundation/IO/Network/LinkMonitor.h"
#include "Stroika/Foundation/IO/Network/Neighbors.h"
#include "Stroika/Foundation/IO/Network/Transfer/Connection.h"
#include "Stroika/Foundation/Time/Realtime.h"

#include "Stroika/Frameworks/NetworkMonitor/Ping.h"

#include "NetworkInterfaces.h"

#include "Networks.h"

using namespace std;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::IO::Network;

using DataExchange::VariantValue;
using Execution::IntervalTimer;
using Execution::Synchronized;
using IO::Network::URI;
using Stroika::Foundation::Common::GUID;

using namespace WhyTheFuckIsMyNetworkSoSlow;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::Discovery;

// Comment this in to turn on aggressive noisy DbgTrace in this module
//#define USE_NOISY_TRACE_IN_THIS_MODULE_ 1

namespace {
    optional<InternetAddress> LookupExternalInternetAddress_ ()
    {
        /*
         * Alternative sources for this information:
         *
         *  o   http://api.ipify.org/
         *  o   http://myexternalip.com/raw
         */
        static const URI kSources_[]{
            URI{"http://api.ipify.org/"sv},
            URI{"http://myexternalip.com/raw"sv},
        };
        constexpr Time::DurationSeconds kTimeout_{5s};
        // @todo - when one fails, we should try the other first next time
        for (const auto& url : kSources_) {
#if qStroika_Version_FullVersion < Stroika_Make_FULL_VERSION(3, 0, qStroika_Version_Stage_Dev, 27, 1)
            Execution::Thread::CheckForInterruption ();
#endif
            try {
                // this goes through the gateway, not necesarily this network, if we had multiple networks with gateways!
                auto&& connection = IO::Network::Transfer::Connection::New ();
                connection.SetTimeout (kTimeout_);
                return IO::Network::InternetAddress{connection.GET (url).GetDataTextInputStream ().ReadAll ().Trim ()};
            }
            catch (const Execution::Thread::AbortException&) {
                Execution::ReThrow ();
            }
            catch (...) {
                DbgTrace ("ignore exception fetching public(external) IP address: {}"_f, current_exception ());
            }
        }
        return nullopt;
    }
}

/*
 ********************************************************************************
 ***************************** Discovery::Network *******************************
 ********************************************************************************
 */
bool Discovery::Network::Contains (const InternetAddress& i) const
{
    for (const auto& nwa : fNetworkAddresses) {
        if (nwa.GetRange ().Contains (i)) {
            return true;
        }
    }
    return false;
}

String Discovery::Network::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "GUID: "sv << fGUID << ", "sv;
    sb << "IP-Address: "sv << fNetworkAddresses << ", "sv;
    sb << "Names: "sv << fNames << ", "sv;
    sb << "Seen: "sv << fSeen << ", "sv;
    sb << "Gateways: "sv << fGateways << ", "sv;
    sb << "GatewayHardwareAddresses: "sv << fGatewayHardwareAddresses << ", "sv;
    sb << "DNS-Servers: "sv << fDNSServers << ", "sv;
    sb << "Attached-Network-Interfaces: "sv << fAttachedNetworkInterfaces << ", "sv;
#if qStroika_Foundation_Debug_AssertionsChecked
    sb << "DebugProps: "sv << fDebugProps;
#endif
    sb << "}"sv;
    return sb;
}

namespace {
    // when monitors code improved (https://stroika.atlassian.net/browse/STK-937)
    // fix this to use a shared intstance - shared with devices montitor
    Synchronized<Collection<NeighborsMonitor::Neighbor>> sCachedNeighbors_;
    struct KeepCachedMonitorsUpToDate_ {
        NeighborsMonitor fMonitor_{};
        void             DoOnce ()
        {
            Debug::TraceContextBumper ctx{"KeepCachedMonitorsUpToDate_ TIMER HANDLER"}; // to debug https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/78
            sCachedNeighbors_.store (fMonitor_.GetNeighbors ());
        }
    };
    KeepCachedMonitorsUpToDate_ sKeepCachedMonitorsUpToDate_;
    /*
     *  A gateway's hardware address is what identifies its network (Documentation/Design.md, "Matching"), so a gateway missing
     *  from the cached neighbors leaves its network identified less surely. So for an IPv4 address not there, read the neighbors again, and if it is still
     *  missing, ping it - sending it anything makes the OS ARP for it - and read them once more. At most once a minute per
     *  address (as often as the timer reads the neighbors anyway), so one that never answers costs no more than that. The
     *  neighbors are ARP's, so IPv4 only: an IPv6 address is just looked up.
     */
    optional<String> LookupHardwareAddress_ (const InternetAddress& ia)
    {
        auto lookup = [&] () -> optional<String> {
            for (const NeighborsMonitor::Neighbor& i : sCachedNeighbors_.load ()) {
                if (i.fInternetAddress == ia) {
                    return i.fHardwareAddress;
                }
            }
            return nullopt;
        };
        if (optional<String> r = lookup ()) {
            return r;
        }
        if (ia.GetAddressFamily () != InternetAddress::AddressFamily::V4) {
            return nullopt;
        }
        static Synchronized<Mapping<InternetAddress, Time::TimePointSeconds>> sLastForced_;
        auto                   lastForced = sLastForced_.rwget (); // till done, so another thread asking meanwhile gets what this one finds
        Time::TimePointSeconds now        = Time::GetTickCount ();
        if (optional<Time::TimePointSeconds> last = lastForced->Lookup (ia); last and now - *last < 1min) {
            return lookup ();
        }
        lastForced->Add (ia, now);
        DbgTrace ("LookupHardwareAddress_: {} not in the cached neighbors, so reading them again"_f, ia);
        sKeepCachedMonitorsUpToDate_.DoOnce ();
        if (optional<String> r = lookup ()) {
            return r;
        }
        DbgTrace ("LookupHardwareAddress_: {} still not a neighbor, so pinging it"_f, ia);
        IgnoreExceptionsExceptThreadAbortForCall (Stroika::Frameworks::NetworkMonitor::Ping::Pinger{ia}.RunOnce ());
        sKeepCachedMonitorsUpToDate_.DoOnce ();
        return lookup ();
    }
}

namespace {
    /*
     *  The way out to the internet: the gateways of all the active networks. By another one, this machine may have another
     *  external address.
     */
    struct WayOut_ {
        Set<InternetAddress> fGateways;
        Set<String>          fGatewayHardwareAddresses;

        bool operator== (const WayOut_&) const = default;
    };
    WayOut_ GetWayOut_ (const Iterable<Network>& networks)
    {
        WayOut_ result;
        for (const Network& n : networks) {
            result.fGateways += n.fGateways;
            result.fGatewayHardwareAddresses += n.fGatewayHardwareAddresses;
        }
        return result;
    }

    /*
     *  What sites on the internet say of this machine's address there.
     *
     *  A thread of its own asks them (AskInternetLoop_), and a list of the networks has what is known by then. It never waits
     *  for them: most of WTF needs that list, and when the internet is down, each site takes until its timeout.
     */
    struct FromInternet_ {
        WayOut_                           fWayOut; // by which they were asked
        optional<InternetAddress>         fExternalAddress;
        optional<GEOLocationInformation>  fGEOLocInfo;
        optional<InternetServiceProvider> fISP;

        bool operator== (const FromInternet_&) const = default;
    };
    Synchronized<FromInternet_>          sFromInternet_;
    unique_ptr<Execution::WaitableEvent> sAskInternet_; // set to ask now - while the Activator exists
    Execution::Thread::Ptr               sAskInternetThread_;
    void                                 AskInternetLoop_ ();
}

/*
 ********************************************************************************
 ********************** Discovery::NetworksMgr::Activator ***********************
 ********************************************************************************
 */
namespace {
    constexpr Time::DurationSeconds                        kDefaultItemCacheLifetime_{20s};
    bool                                                   sActive_{false};
    unique_ptr<IntervalTimer::Adder>                       sIntervalTimerAdder_;
    Cache::SynchronizedTimedCache<void, Sequence<Network>> sActiveNetworksCache_;
}

Discovery::NetworksMgr::Activator::Activator ()
{
    DbgTrace ("Discovery::NetworksMgr::Activator::Activator: activating network discovery"_f);
    Require (not sActive_);
    sActive_ = true;
    sIntervalTimerAdder_ =
        make_unique<IntervalTimer::Adder> ([] () { sKeepCachedMonitorsUpToDate_.DoOnce (); }, 1min, IntervalTimer::Adder::eRunImmediately);
    sAskInternet_       = make_unique<Execution::WaitableEvent> ();
    sAskInternetThread_ = Execution::Thread::New (AskInternetLoop_, Execution::Thread::eAutoStart, "Ask internet"sv);
}

Discovery::NetworksMgr::Activator::~Activator ()
{
    DbgTrace ("Discovery::NetworksMgr::Activator::~Activator: deactivating network discovery"_f);
    Require (sActive_);
    Execution::Thread::SuppressInterruptionInContext suppressInterruption; // must complete this abort and wait for done - this cannot abort/throw
    sAskInternetThread_.AbortAndWaitForDone ();                            // before the rest: it uses it
    sAskInternetThread_ = nullptr;
    sAskInternet_.reset ();
    sActive_ = false;
    sIntervalTimerAdder_.reset ();
}

/*
 ********************************************************************************
 **************************** Discovery::NetworksMgr ****************************
 ********************************************************************************
 */
namespace {
    /*
     *  The active networks, with all this machine knows of them by itself: so without what is in FromInternet_
     */
    Collection<Network> CollectActiveNetworksLocally_ (optional<Time::DurationSeconds> allowedStaleness = {})
    {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
        Debug::TraceContextBumper ctx{"Discovery::CollectActiveNetworksLocally_"};
#endif
        Require (sActive_);

        auto genProperNetworkIDAndSeen = [] (Network* nw) {
            static Execution::Synchronized<Collection<Network>> sExistingNetworks_;
            RequireNotNull (nw);
            Require (nw->fGUID == GUID{});
            auto existingNWsLock = sExistingNetworks_.rwget ();
            for (const Network& nwi : existingNWsLock.load ()) {
                if (nwi.fGateways == nw->fGateways and nwi.fNetworkAddresses == nw->fNetworkAddresses) {
                    nw->fGUID = nwi.fGUID;
                    nw->fSeen = nwi.fSeen;
                    return;
                }
            }
            nw->fGUID = GUID::GenerateNew ();
            auto now  = Time::DateTime::Now ();
            nw->fSeen = Range<DateTime>{now, now, Traversal::RangeOpenness::eFullyClosed};
            existingNWsLock->Add (*nw);
        };
        auto genCIDRsFromBindings = [] (const Iterable<CIDR>& bindings) -> Set<CIDR> {
            Set<CIDR> cidrs;
            for (const CIDR& nib : bindings) {
                if (not kIncludeMulticastAddressesInDiscovery) {
                    if (nib.GetBaseInternetAddress ().IsMulticastAddress ()) {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                        DbgTrace ("CollectActiveNetworks_: interface={}; ia={} binding ignored because IsMulticastAddress"_f, i.fGUID, nib.fInternetAddress);
#endif
                        continue; // skip multicast addresses, because they don't really refer to a device
                    }
                }
                if (not kIncludeLinkLocalAddressesInDiscovery) {
                    if (nib.GetBaseInternetAddress ().IsLinkLocalAddress ()) {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                        DbgTrace ("CollectActiveNetworks_: interface={}; ia={} binding ignored because IsLinkLocalAddress"_f, i.fGUID, nib.fInternetAddress);
#endif
                        continue; // skip link-local addresses, they are only used for special purposes like discovery, and aren't part of the network
                    }
                }
                if (nib.GetBaseInternetAddress ().GetAddressSize ().has_value ()) {
                    // Guess CIDR prefix is max (so one address - bad guess) - if we cannot read from adapter
                    cidrs += CIDR{nib.GetBaseInternetAddress (), nib.GetNumberOfSignificantBits ()};
                }
            }
            // One CIDR can lie inside another - an interface's own IPv6 /128 inside its /64 - so keep only those no other one
            // contains: interfaces on one network then compare equal. Quadratic, as an interface has few CIDRs
            return cidrs.Where ([&cidrs] (const CIDR& c) {
                bool subsumed = cidrs.Any ([&c] (const CIDR& other) {
                    return other.GetNumberOfSignificantBits () < c.GetNumberOfSignificantBits () and other.GetRange ().Contains (c.GetRange ());
                });
                if (subsumed) {
                    DbgTrace ("Dropping CIDR {}, inside another of the interface's"_f, c);
                }
                return not subsumed;
            });
        };

        Collection<Network> accumResults;
        for (const NetworkInterface& i : Discovery::NetworkInterfacesMgr::sThe.CollectActiveNetworkInterfaces (allowedStaleness)) {
            if (not i.fBindings.fAddressRanges.empty ()) {
                Network nw;
                {
                    Set<CIDR> cidrs = genCIDRsFromBindings (i.fBindings.fAddressRanges);

                    // See if the network has already been found. VERY TRICKY - cuz ambiguous concept a network. Mostly follow my
                    // intuition - now - that a network CAN comprise multiple CIDRs - like a WIFI card and ETHERNET all with the same V4 and V6 scopes - they
                    // are one network.

                    // erase for now cuz added at the end (and copied all the data over so effectively merging)
                    for (Iterator<Network> ni = accumResults.begin (); ni != accumResults.end (); ++ni) {
                        if (cidrs == ni->fNetworkAddresses) {
                            nw = *ni;
                            accumResults.erase (ni);
                            break;
                        }
                    }
                    nw.fNetworkAddresses = cidrs;
                }
                if (not nw.fNetworkAddresses.empty ()) {
                    if (i.fGateways) {
                        for (const InternetAddress& gw : *i.fGateways) {
                            nw.fGateways += gw;
                            // @todo add HW addr or gateway - if that address is there now.
                            if (auto hwa = LookupHardwareAddress_ (gw)) {
                                nw.fGatewayHardwareAddresses += *hwa;
                            }
                        }
                    }
                    if (i.fDNSServers) {
                        nw.fDNSServers += *i.fDNSServers;
                    }
                    nw.fAttachedNetworkInterfaces += i.fGUID;

                    // Stroika IO::Network::Interface::fNetworkGUID field appears useless - since only defined on windows and not really documented what it means
                    // and doesn't appear to vary interestingly (maybe didnt test enough) - like my virtual adapters and localhost adapter alll have same network as
                    // the real ethernet adapter).
                    // -- LGP 2018-12-16
                    if (nw.fGUID == GUID{}) {
                        genProperNetworkIDAndSeen (&nw);
                    }
                    nw.fSeen = nw.fSeen.Extend (Time::DateTime::Now ());

                    nw.fNames.Add (i.fFriendlyName, 25); // unsure how to sort out priorities and/or dups if same net on multiple interfaces...

#if qStroika_Foundation_Debug_AssertionsChecked
                    // nothing useful to add yet
                    nw.fDebugProps.Add (
                        "test"sv, VariantValue{Mapping<String, VariantValue>{pair<String, VariantValue>{"updatedAt"sv, Time::DateTime::Now ()}}});
#endif

                    accumResults += nw;
                }
                else {
                    DbgTrace ("Skipping interface {} - cuz bindings bad address"_f, i);
                }
            }
        }

        return accumResults;
    }

    /*
     *  sAskInternetThread_: asks when sAskInternet_ is set, and now and then, as the external address can change. When no
     *  site answers, what they said before still holds for its way out: so in an outage, the ISP's name stays.
     */
    void AskInternetLoop_ ()
    {
        constexpr Time::DurationSeconds kAskEvery_{30s}; // where the address is, is asked less often: GEOLocAndISPLookup caches it
        Debug::TraceContextBumper       ctx{"Discovery::AskInternetLoop_"};
        while (true) {
            sAskInternet_->WaitQuietly (kAskEvery_);
            sAskInternet_->Reset ();
            try {
                auto          getWayOutNow = [] () { return GetWayOut_ (CollectActiveNetworksLocally_ (0s)); };
                const WayOut_ wayOut       = getWayOutNow ();
                if (wayOut.fGateways.empty ()) {
                    continue;
                }
                const optional<InternetAddress> address = LookupExternalInternetAddress_ ();
                if (not address) {
                    continue;
                }
                const FromInternet_ before = sFromInternet_.load ();
                FromInternet_       now    = before;
                if (before.fWayOut != wayOut or before.fExternalAddress != address) {
                    now = FromInternet_{.fWayOut = wayOut, .fExternalAddress = address};
                }
                try {
                    now.fGEOLocInfo = LookupGEOLocation (*address);
                    now.fISP        = LookupInternetServiceProvider (*address);
                }
                catch (const Execution::Thread::AbortException&) {
                    Execution::ReThrow ();
                }
                catch (...) {
                    DbgTrace ("ignore exception looking up where {} is: {}"_f, *address, current_exception ());
                }
                // if the way out changed meanwhile, that address may be the other one's
                if (now != before and getWayOutNow () == wayOut) {
                    sFromInternet_.store (now);
                    sActiveNetworksCache_.clear (); // so the next list has it
                }
            }
            catch (const Execution::Thread::AbortException&) {
                Execution::ReThrow ();
            }
            catch (...) {
                DbgTrace ("ignore exception asking the internet for this machine's address (will retry): {}"_f, current_exception ());
            }
        }
    }

    Sequence<Network> CollectActiveNetworks_ ()
    {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
        Debug::TraceContextBumper ctx{"Discovery::CollectActiveNetworks_"};
#endif
        Collection<Network> accumResults = CollectActiveNetworksLocally_ ();

        if (FromInternet_ fromInternet = sFromInternet_.load (); fromInternet.fWayOut == GetWayOut_ (accumResults)) {
            for (Iterator<Network> nwi = accumResults.begin (); nwi != accumResults.end (); ++nwi) {
                if (not nwi->fGateways.empty ()) {
                    ///tmphack - eventually support doing lookup through gateway from this network (all gateways on this network)
                    Network nw = *nwi;
                    Memory::AccumulateIf (&nw.fExternalAddresses, fromInternet.fExternalAddress);
                    nw.fGEOLocInfo = fromInternet.fGEOLocInfo;
                    nw.fISP        = fromInternet.fISP;
                    if (nw.fGEOLocInfo and nw.fGEOLocInfo->fCity) {
                        nw.fNames.Add (*nw.fGEOLocInfo->fCity, 50); // before its friendly name, of an arbitrarily chosen interface
                    }
                    accumResults.Update (nwi, nw, &nwi);
                }
            }
        }
        else {
            sAskInternet_->Set ();
        }

        // Score guess best network
        Mapping<GUID, float> netScores; // primitive attempt to find best network to display
        for (auto i = accumResults.begin (); i != accumResults.end (); ++i) {
            float score{};
            if (not i->fGateways.empty ()) {
                score += 20;
            }
            if (not i->fDNSServers.empty ()) {
                score += 5;
            }

            if (i->fExternalAddresses) {
                score += 30;
            }

// put most important interfaces at top of list
#if 0
            // could figure from interfaceids, but probably not worth it
            if ((i->fType == Interface::Type::eEthernet or i->fType == Interface::Type::eWiFi)) {
                score += 3;
            }
#endif
            netScores.Add (i->fGUID, score);
        }
        Sequence<Network> results = Sequence<Network>{accumResults.OrderBy (
            [&] (const Network& l, const Network& r) { return netScores.Lookup (l.fGUID) > netScores.Lookup (r.fGUID); })};
        Assert (results.size () == accumResults.size ());
        Assert (results.size () == netScores.size ());
#if USE_NOISY_TRACE_IN_THIS_MODULE_
        DbgTrace ("returns: {}"_f, results);
#endif
        return results;
    }
}
NetworksMgr NetworksMgr::sThe;

Sequence<Network> Discovery::NetworksMgr::CollectActiveNetworks (optional<Time::DurationSeconds> allowedStaleness) const
{
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    Debug::TraceContextBumper ctx{"Discovery::CollectAllNetworkInterfaces"};
#endif
    Require (sActive_);
    Sequence<Network> results = sActiveNetworksCache_.LookupValue (allowedStaleness.value_or (kDefaultItemCacheLifetime_),
                                                                   [] () { return CollectActiveNetworks_ (); });
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    DbgTrace ("returns: {}"_f, results);
#endif
    return results;
}

Network Discovery::NetworksMgr::GetNetworkByID (const GUID& id, optional<Time::DurationSeconds> allowedStaleness) const
{
    for (const Network& i : CollectActiveNetworks (allowedStaleness)) {
        if (i.fGUID == id) {
            return i;
        }
    }
    Execution::Throw (Execution::Exception<>{"No such network id"sv});
}
