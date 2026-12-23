/*
* Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
*/
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <algorithm>
#include <vector>

#include "Stroika/Foundation/Cache/TimedCache.h"
#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Cryptography/Format.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/IO/Network/Interface.h"
#include "Stroika/Foundation/IO/Network/LinkMonitor.h"

#include "NetworkInterfaces.h"

using namespace std;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::IO::Network;

using Stroika::Foundation::Common::GUID;

using namespace WhyTheFuckIsMyNetworkSoSlow;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::Discovery;

// Comment this in to turn on aggressive noisy DbgTrace in this module
//#define USE_NOISY_TRACE_IN_THIS_MODULE_ 1

/*
 ********************************************************************************
 ************************ Discovery::NetworkInterface ***************************
 ********************************************************************************
 */
NetworkInterface::NetworkInterface (const IO::Network::Interface& src)
    : Interface{src}
{
}

String NetworkInterface::ToString () const
{
    StringBuilder sb = Interface::ToString ().SubString (0, -1);
    sb << "GUID: "sv << fGUID;
    sb << "}"sv;
    return sb;
}

/*
 ********************************************************************************
 ****************** Discovery::NetworkInterfacesMgr::Activator ******************
 ********************************************************************************
 */
namespace {
    constexpr Time::DurationSeconds kDefaultItemCacheLifetime_{15s};
    bool                            sActive_{false};
}
Discovery::NetworkInterfacesMgr::Activator::Activator ()
{
    DbgTrace ("Discovery::NetworkInterfacesMgr::Activator::Activator: activating network discovery"_f);
    Require (not sActive_);
    sActive_ = true;
}
Discovery::NetworkInterfacesMgr::Activator::~Activator ()
{
    DbgTrace ("Discovery::NetworkInterfacesMgr::Activator::~Activator: deactivating network discovery"_f);
    Require (sActive_);
    Execution::Thread::SuppressInterruptionInContext suppressInterruption; // must complete this abort and wait for done - this cannot abort/throw
    sActive_ = false;
    // @todo must shutdown any background threads
}

namespace {
    /*
     *  Generate a UNIQUE ID for each local interface (so unique for lifetime of this process). Will use IntegratedModel::Mgr
     *  to generate/map to longer-lived IDs.
     */
#if 0
OLD
     *  For now, always hash the InternalInterfaceID into a new ID. But later will want to somehow match
     *  against data in a database to assure we are always appropriately re-using interface ids (by making them
     *  relative to some host id perhaps).
     *
     *  We used to just re-use the GUID if it happened to be already in the form of a GUID (generally true on windows)
     *  but appears no guarantee even there, and if we want to track connection to that low level id, we should capture it
     *  as a separate datum.
#endif
    GUID MapCurrentProcessInternalInterfaceIDToReportedProcessLifetimeGUID_ (const String& internalInterfaceID)
    {
#if 1
        static Execution::Synchronized<Mapping<String, GUID>> sCacheOfAllGUIDs_;
        auto                                                  l = sCacheOfAllGUIDs_.rwget ();
        if (auto o = l->Lookup (internalInterfaceID)) {
            return *o;
        }
        else {
            auto result = GUID::GenerateNew ();
            l->Add (internalInterfaceID, result);
            return result;
        }
#else
        using namespace Stroika::Foundation::Cryptography::Digest;
        // @todo must try to re-use IDs (during run session) but not this strongly - so keep cache of map
        // and add new random GUID when internalInterface not found.
        // So keep list of all iterface IDs EVER seen (during this process run)
        return Hash<String, Digester<Algorithm::MD5>, GUID>{}(internalInterfaceID);
#endif
    }
}

namespace {
    /*
     *  Whether i only joins a container or a VM to this host's network: host-internal, with no address but a link-local one. On Linux,
     *  that is the host's end of each container's cable (veth...), and each VM's (vnet...): docker makes a new one, under a new name,
     *  each time a container starts. It tells nothing more about the network: the container's bridge (e.g. docker0) has the
     *  network's address and carries the same traffic, and the container or VM itself is listed as a device.
     *
     *  Not the NIC under a bridge (e.g. enp14s0 under br0), which has no address either: it leads off the host.
     */
    bool IsContainerOrVMLink_ (const IO::Network::Interface& i)
    {
        return i.fHostInternal == true and i.fType != IO::Network::Interface::Type::eLoopback and
               i.fBindings.fAddresses.All ([] (const InternetAddress& a) { return a.IsLinkLocalAddress (); });
    }

    Collection<NetworkInterface> CollectAllNetworkInterfaces_ ()
    {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
        Debug::TraceContextBumper ctx{"CollectAllNetworkInterfaces_"};
#endif
        Require (sActive_);
        SystemInterfacesMgr      sysNetInterfaces;
        vector<NetworkInterface> results;
        for (const IO::Network::Interface& i : sysNetInterfaces.GetAll ()) {
            if (IsContainerOrVMLink_ (i)) {
                continue;
            }
            NetworkInterface ni{i};
            {
                ni.fGUID = MapCurrentProcessInternalInterfaceIDToReportedProcessLifetimeGUID_ (i.fInterfaceID);
#if qStroika_Foundation_Debug_AssertionsChecked
                // nothing useful to add yet
                ni.fDebugProps.Add (
                    "test"sv, VariantValue{Mapping<String, VariantValue>{pair<String, VariantValue>{"updatedAt"sv, Time::DateTime::Now ()}}});
#endif
            }
            results.push_back (ni);
        }
#if USE_NOISY_TRACE_IN_THIS_MODULE_
        DbgTrace ("returns: {}", results);
#endif
        return results;
    }
}

/*
 ********************************************************************************
 *********************** Discovery::NetworkInterfacesMgr ************************
 ********************************************************************************
 */
NetworkInterfacesMgr NetworkInterfacesMgr::sThe;

Collection<NetworkInterface> Discovery::NetworkInterfacesMgr::CollectAllNetworkInterfaces (optional<Time::DurationSeconds> allowedStaleness) const
{
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    Debug::TraceContextBumper ctx{"Discovery::CollectAllNetworkInterfaces"};
#endif
    Require (sActive_);
    Collection<NetworkInterface>                                             results;
    static Cache::SynchronizedTimedCache<void, Collection<NetworkInterface>> sCache_;
    results = sCache_.LookupValue (allowedStaleness.value_or (kDefaultItemCacheLifetime_),
                                   [] () -> Collection<NetworkInterface> { return CollectAllNetworkInterfaces_ (); });
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    DbgTrace ("returns: {}"_f, results);
#endif
    return results;
}

Collection<NetworkInterface> Discovery::NetworkInterfacesMgr::CollectActiveNetworkInterfaces (optional<Time::DurationSeconds> allowedStaleness) const
{
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    Debug::TraceContextBumper ctx{"Discovery::CollectActiveNetworkInterfaces"};
#endif
    Require (sActive_);
    Collection<NetworkInterface> results = CollectAllNetworkInterfaces (allowedStaleness).Where ([] (const NetworkInterface& i) {
        return i.fType != Interface::Type::eLoopback and i.fStatus and i.fStatus->Contains (Interface::Status::eRunning);
    });
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    DbgTrace ("returns: {}"_f, results);
#endif
    return results;
}
