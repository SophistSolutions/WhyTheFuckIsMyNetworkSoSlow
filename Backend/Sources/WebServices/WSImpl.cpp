/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#if qStroika_HasComponent_boost
#include <boost/version.hpp>
#endif
#if qStroika_HasComponent_libcurl
// For CURLCode define
#include <curl/curl.h>
#endif
#if qStroika_HasComponent_sqlite
#include <sqlite/sqlite3.h>
#endif
#if qStroika_HasComponent_OpenSSL
#include <openssl/opensslv.h>
#endif

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Common/SystemConfiguration.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/Database/SQL/SQLite.h"
#include "Stroika/Foundation/Debug/TimingTrace.h"
#include "Stroika/Foundation/Execution/IntervalTimer.h"
#include "Stroika/Foundation/Execution/Process.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/IO/Network/DNS.h"
#include "Stroika/Foundation/IO/Network/HTTP/ClientErrorException.h"
#include "Stroika/Foundation/IO/Network/Interface.h"
#include "Stroika/Foundation/IO/Network/LinkMonitor.h"
#include "Stroika/Foundation/Time/DateTime.h"

#include "Stroika/Frameworks/NetworkMonitor/Ping.h"
#include "Stroika/Frameworks/NetworkMonitor/Traceroute.h"

#include "Stroika/Frameworks/SystemPerformance/Capturer.h"
#include "Stroika/Frameworks/SystemPerformance/Instruments/CPU.h"
#include "Stroika/Frameworks/SystemPerformance/Instruments/Memory.h"
#include "Stroika/Frameworks/SystemPerformance/Instruments/Process.h"
#include "Stroika/Frameworks/SystemPerformance/Measurement.h"

#include "Stroika/Current-Version.h"

#include "../Common/AppConfiguration.h"
#include "../Common/BLOBMgr.h"
#include "../Common/DB.h"
#include "../Common/OperationalStatistics.h"
#include "../Discovery/Devices.h"
#include "../IntegratedModel/Mgr.h"

#include "AppVersion.h"

#include "WSImpl.h"

// Comment this in to turn on aggressive noisy DbgTrace in this module
//#define USE_NOISY_TRACE_IN_THIS_MODULE_ 1

using namespace std;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Time;

using namespace Stroika::Frameworks::SystemPerformance;

using IO::Network::URI;
using Stroika::Foundation::Common::GUID;
using Stroika::Foundation::IO::Network::HTTP::ClientErrorException;

using namespace WhyTheFuckIsMyNetworkSoSlow;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices;

namespace {

    static const Duration kCaptureFrequency_ = 30s;

    struct MyCapturer_ final : Capturer {
    public:
        Instruments::CPU::Instrument fCPUInstrument{};
        Instruments::Process::Instrument fProcessInstrument{Instruments::Process::Options{.fRestrictToPIDs = Set<pid_t>{GetCurrentProcessID ()}}};
        MyCapturer_ ()
        {
            AddCaptureSet (CaptureSet{kCaptureFrequency_, {fCPUInstrument, fProcessInstrument}});
        }
    };
}

/*
 ********************************************************************************
 ************************************* WSImpl ***********************************
 ********************************************************************************
 */
struct WSImpl::Rep_ {
    MyCapturer_                                       fMyCapturer;
    function<void (const WithWebServerCallbackType&)> fForEachWebServer;
    function<WebServerStatus ()>                      fGetWebServerStatus;
};
WSImpl::WSImpl (function<void (const WithWebServerCallbackType&)> forEachWebServer, function<WebServerStatus ()> getWebServerStatus)
    : fRep_{make_shared<Rep_> ()}
{
    fRep_->fForEachWebServer   = forEachWebServer;
    fRep_->fGetWebServerStatus = getWebServerStatus;
}

About WSImpl::GetAbout () const
{
    DbgTrace ("intervalutimertasks={}"_f, IntervalTimer::Manager::sThe.GetAllRegisteredTasks ()); // to debug https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/78
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    using APIServerInfo  = About::APIServerInfo;
    using ComponentInfo  = APIServerInfo::ComponentInfo;
    using CurrentMachine = APIServerInfo::CurrentMachine;
    using CurrentProcess = APIServerInfo::CurrentProcess;
    using APIEndpoint    = APIServerInfo::APIEndpoint;
    using Database       = APIServerInfo::Database;
    static const Sequence<ComponentInfo> kAPIServerComponents_{initializer_list<ComponentInfo>{
        ComponentInfo{"Stroika"sv, Common::Version{qStroika_Version_FullVersion}.AsPrettyVersionString (), URI{"https://github.com/SophistSolutions/Stroika"}}
#if qStroika_HasComponent_OpenSSL
        ,
        ComponentInfo{"OpenSSL"sv, OPENSSL_VERSION_TEXT, URI{"https://www.openssl.org/"}}
#endif
#if qStroika_HasComponent_libcurl
        ,
        ComponentInfo{"libcurl"sv, LIBCURL_VERSION, URI{"https://curl.se/"}}
#endif
#if qStroika_HasComponent_boost
        ,
        ComponentInfo{"boost"sv, String{BOOST_LIB_VERSION}}
#endif
#if qStroika_HasComponent_sqlite
        ,
        ComponentInfo{"sqlite"sv, SQLITE_VERSION, URI{"https://www.sqlite.org"}}
#endif
    }};
    auto now = DateTime::Now ();
    auto measurements = fRep_->fMyCapturer.mostRecentMeasurements (); // capture results on a regular cadence with MyCapturer, and just report the latest stats

    CurrentMachine machineInfo = [this, now, &measurements] () {
        CurrentMachine    result;
        static const auto kOS_  = OperatingSystem{GetSystemConfiguration_ActualOperatingSystem ().fTokenName,
                                                  GetSystemConfiguration_ActualOperatingSystem ().fPrettyNameWithVersionDetails};
        result.fDevice          = IntegratedModel::Mgr::sThe.GetThisDeviceID ();
        result.fOperatingSystem = kOS_;
        if (auto o = GetSystemConfiguration_BootInformation ().fBootedAt) {
            result.fMachineUptime = now - *o;
        }
        if (auto om = fRep_->fMyCapturer.fCPUInstrument.MeasurementAs<Instruments::CPU::Info> (measurements)) {
            result.fRunQLength    = om->fRunQLength;
            result.fTotalCPUUsage = om->fTotalCPUUsage;
        }
        return result;
    }();

    CurrentProcess processInfo = [this, now, &measurements] () {
        CurrentProcess result;
        if (auto om = fRep_->fMyCapturer.fProcessInstrument.MeasurementAs<Instruments::Process::Info> (measurements)) {
            Assert (om->size () == 1);
            Instruments::Process::ProcessType thisProcess = (*om)[GetCurrentProcessID ()];
            if (auto o = thisProcess.fProcessStartedAt) {
                result.fProcessUptime = now - *o;
            }
            result.fAverageCPUTimeUsed = thisProcess.fAverageCPUTimeUsed ? thisProcess.fAverageCPUTimeUsed->count () : optional<double>{};
            result.fWorkingOrResidentSetSize = Memory::NullCoalesce (thisProcess.fWorkingSetSize, thisProcess.fResidentMemorySize);
            result.fCombinedIOReadRate       = thisProcess.fCombinedIOReadRate;
            result.fCombinedIOWriteRate      = thisProcess.fCombinedIOWriteRate;
        }
        return result;
    }();

    Common::OperationalStatisticsMgr::Statistics stats    = Common::OperationalStatisticsMgr::sThe.GetStatistics ();
    APIEndpoint                                  apiStats = [&] () {
        APIEndpoint r;
        r.fCallsCompleted        = stats.fRecentAPI.fCallsCompleted;
        r.fCallTimes             = stats.fRecentAPI.fCallTimes;
        r.fErrors                = stats.fRecentAPI.fErrors;
        r.fMedianRunningAPITasks = stats.fRecentAPI.fMedianRunningAPITasks;
        return r;
    }();
    APIServerInfo::WebServer webServerStats = [&] () {
        // http's and https's together. Each one's durations are medians and the like, which do not combine: so summarize all the
        // connections' afresh
        using Stroika::Frameworks::WebServer::Connection;
        using Stroika::Frameworks::WebServer::ConnectionManager;
        About::APIServerInfo::WebServer r;
        ThreadPool::Statistics          allTasks;
        Sequence<Connection::Stats>     allConnections;
        fRep_->fForEachWebServer ([&] (const ConnectionManager& cm) {
            ConnectionManager::Statistics rr = cm.statistics ();
            r.fThreadPool.fThreads += static_cast<unsigned int> (rr.fThreadPool.fThreadEntryCount); // todo beginning of data to report
            r.fThreadPool.fTasksStillQueued += rr.fThreadPool.fNumberOfTasksAdded - rr.fThreadPool.fNumberOfTasksCompleted;
            allTasks.fNumberOfTasksReporting += rr.fThreadPool.fNumberOfTasksReporting;
            allTasks.fTotalTimeConsumed += rr.fThreadPool.fTotalTimeConsumed;
            r.fConnections.fNumberOfOpenConnections += rr.fConnections.fNumberOfOpenConnections;
            r.fConnections.fNumberOfActiveConnections += rr.fConnections.fNumberOfActiveConnections;
            r.fConnections.fConnectionsPiningForTheFjords += rr.fConnections.fConnectionsPiningForTheFjords;
            allConnections.AppendAll (cm.connections ());
        });
        r.fThreadPool.fAverageTaskRunTime = allTasks.GetMeanTimeConsumed ();
        const TimePointSeconds tickNow    = Time::GetTickCount ();
        auto                   summarize  = [&] (const function<optional<Duration> (const Connection::Stats&)>& durationOf) {
            return Math::ComputeCommonStatistics (allConnections.Map<Sequence<Duration>> (durationOf));
        };
        auto requestDuration = [=] (const Connection::Stats& c) -> optional<Duration> {
            if (c.fMostRecentMessage) {
                return c.fMostRecentMessage->ReplaceEnd (min (c.fMostRecentMessage->GetUpperBound (), tickNow)).GetDistanceSpanned ();
            }
            return nullopt;
        };
        r.fConnections.fDurationOfOpenConnections = summarize ([=] (const Connection::Stats& c) { return Duration{tickNow - c.fCreatedAt}; });
        r.fConnections.fDurationOfOpenConnectionsRequests = summarize (requestDuration);
        r.fConnections.fDurationOfActiveConnectionsRequests =
            summarize ([=] (const Connection::Stats& c) { return c.fActive == true ? requestDuration (c) : nullopt; });
        return r;
    }();
    Database dbStats = [&] () {
        Database r;
        r.fReads              = stats.fRecentDB.fReads;
        r.fWrites             = stats.fRecentDB.fWrites;
        r.fErrors             = stats.fRecentDB.fErrors;
        r.fReadDurationStats  = stats.fRecentDB.fReadDurationStats;
        r.fWriteDurationStats = stats.fRecentDB.fWriteDurationStats;
        r.fFileSize           = IntegratedModel::Mgr::sThe.GetDBFileSize ();
        return r;
    }();
    auto healthcheck = healthcheck_GET ();

    return About{AppVersion::kVersion,
                 APIServerInfo{.fVersion           = AppVersion::kVersion,
                               .fComponentVersions = kAPIServerComponents_,
                               .fCurrentMachine    = machineInfo,
                               .fCurrentProcess    = processInfo,
                               .fAPIEndpoint       = apiStats,
                               .fWebServer         = webServerStats,
                               .fDatabase          = dbStats},
                 healthcheck};
}

HealthStatus WSImpl::healthcheck_GET () const
{
    HealthStatus result;
    fRep_->fForEachWebServer ([&] (const Stroika::Frameworks::WebServer::ConnectionManager& cm) {
        Stroika::Frameworks::WebServer::ConnectionManager::Statistics rr = cm.statistics ();
        if (rr.fConnections.fConnectionsPiningForTheFjords != 0) {
            // add warnings; grab connections and add warnings for bad ones...
            Sequence<String> warnings = result.fWarnings.value_or (Sequence<String>{}); // http's, e.g., when this is https's
            warnings += "connectionsPiningForTheFjords: {}"_f(rr.fConnections.fConnectionsPiningForTheFjords);
            auto connections = cm.connections ();
            auto now         = Time::GetTickCount ();
            for (auto c : connections) {
                if (c.fActive == true and c.fMostRecentMessage) {
                    Duration d = c.fMostRecentMessage->ReplaceEnd (min (c.fMostRecentMessage->GetUpperBound (), now)).GetDistanceSpanned ();
                    if (d >= cm.options ().fConnectionPiningForTheFjordsDelay) {
                        warnings += "connection: {}"_f(c);
                    }
                }
            }
            result.fWarnings = warnings;
        }
        result.fOK = true; // @todo add period interval check for webserver stats - and report to LOGGER when bad as well
    });
    return result;
}

tuple<Memory::BLOB, optional<DataExchange::InternetMediaType>> WSImpl::GetBLOB (const GUID& guid) const
{
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    return Common::BLOBMgr::sThe.GetBLOB (guid);
}

Sequence<String> WSImpl::GetDevices (const optional<Set<GUID>>& ids, const optional<DeviceSortParameters>& sort) const
{
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    return GetDevices_Recurse (ids, sort).Map<Sequence<String>> ([] (const WebServices::Device& n) { return n.fID.As<String> (); });
}

Sequence<BackendApp::WebServices::Device> WSImpl::GetDevices_Recurse (const optional<Set<GUID>>& ids, const optional<DeviceSortParameters>& sort) const
{
    using BackendApp::WebServices::Device;
    Debug::TraceContextBumper                       ctx{"WSImpl::GetDevices_Recurse", "sort={}"_f, sort};
    Debug::TimingTrace                              ttrc{L"WSImpl::GetDevices_Recurse", 100ms};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;

    // Compute effective sort Search Terms - filling in optional values
    Sequence<DeviceSortParameters::SearchTerm> searchTerms;
    {
        if (sort) {
            searchTerms = sort->fSearchTerms;
        }
        if (searchTerms.empty ()) {
            searchTerms += DeviceSortParameters::SearchTerm{DeviceSortParameters::SearchTerm::By::ePriority, false};
        }
        for (auto i = searchTerms.begin (); i != searchTerms.end (); ++i) {
            if (not i->fAscending.has_value ()) {
                auto p = *i;
                switch (p.fBy) {
                    case DeviceSortParameters::SearchTerm::By::ePriority:
                        p.fAscending = false;
                        break;
                    default:
                        p.fAscending = true;
                        break;
                }
                searchTerms.Update (i, p);
            }
        }
    }

    // Compute effective sortCompareNetwork - as a set of CIDRs
    optional<Set<CIDR>> sortCompareNetwork;
    if (sort and sort->fCompareNetwork) {
        // CIDR will contain a / and GUID won't so use that to distinguish
        if (sort->fCompareNetwork->Contains (L"/"_k)) {
            sortCompareNetwork = Set<CIDR>{CIDR{*sort->fCompareNetwork}}; // OK to throw if invalid
        }
        else {
            if (auto n = IntegratedModel::Mgr::sThe.GetNetwork (*sort->fCompareNetwork)) {
                sortCompareNetwork = n->fNetworkAddresses;
            }
        }
    }

    Sequence<Device> devices;
    if (ids) {
        for (auto i : *ids) {
            if (auto d = IntegratedModel::Mgr::sThe.GetDevice (i)) {
                devices += *d;
            }
        }
    }
    else {
        devices = IntegratedModel::Mgr::sThe.GetDevices ();
    }

    // Sort them
    for (const DeviceSortParameters::SearchTerm& st : searchTerms) {
        switch (st.fBy) {
            case DeviceSortParameters::SearchTerm::By::ePriority: {
                devices = devices.OrderBy ([st] (const BackendApp::WebServices::Device& lhs, const BackendApp::WebServices::Device& rhs) -> bool {
                    // super primitive sort strategy...
                    auto priFun = [] (const BackendApp::WebServices::Device& d) {
                        int pri = 0;
                        if (d.fTypes and d.fTypes->Contains (Device::DeviceType::ePC)) {
                            pri += 20;
                        }
                        if (d.fTypes and d.fTypes->Contains (Device::DeviceType::eRouter)) {
                            pri += 10;
                        }
                        if (d.fTypes) {
                            pri += 2 * static_cast<int> (d.fTypes->length ());
                        }
                        if (d.fOperatingSystem) {
                            pri += 2;
                        }
                        if (d.fOpenPorts) {
                            pri += static_cast<int> (d.fOpenPorts->length ());
                        }
                        return pri;
                    };
                    int lPri = priFun (lhs);
                    int rPri = priFun (rhs);
                    Assert (st.fAscending);
                    bool ascending = *st.fAscending;
                    return ascending ? (lPri < rPri) : (lPri > rPri);
                });
                break;
                case DeviceSortParameters::SearchTerm::By::eAddress: {
                    devices = devices.OrderBy ([st, sortCompareNetwork] (const BackendApp::WebServices::Device& lhs,
                                                                         const BackendApp::WebServices::Device& rhs) -> bool {
                        Assert (st.fAscending);
                        bool ascending = *st.fAscending;
                        auto lookup    = [=] (const BackendApp::WebServices::Device& d) -> InternetAddress {
                            if (sortCompareNetwork) {
                                // if multiple, grab the first (somewhat arbitrary) - maybe should grab the least?
                                for (const InternetAddress& ia : d.GetInternetAddresses ()) {
                                    if (sortCompareNetwork->Any ([&] (const CIDR& cidr) { return cidr.GetRange ().Contains (ia); })) {
                                        return ia;
                                    }
                                }
                                return ascending ? InternetAddress::max () : InternetAddress::min (); // not matching always show up at end of list
                            }
                            else {
                                // @todo - consider which address to use? maybe least if ascending, and max if decesnding?
                                return d.GetInternetAddresses ().NthValue (0);
                            }
                        };
                        InternetAddress l = lookup (lhs);
                        InternetAddress r = lookup (rhs);
                        return ascending ? (l < r) : (l > r);
                    });
                } break;
                case DeviceSortParameters::SearchTerm::By::eName: {
                    devices = devices.OrderBy ([st, sortCompareNetwork] (const BackendApp::WebServices::Device& lhs,
                                                                         const BackendApp::WebServices::Device& rhs) -> bool {
                        Assert (st.fAscending);
                        bool ascending = *st.fAscending;
                        return ascending ? (lhs.fNames.GetName () < rhs.fNames.GetName ()) : (lhs.fNames.GetName () > rhs.fNames.GetName ());
                    });
                } break;
                case DeviceSortParameters::SearchTerm::By::eType: {
                    devices = devices.OrderBy ([st, sortCompareNetwork] (const BackendApp::WebServices::Device& lhs,
                                                                         const BackendApp::WebServices::Device& rhs) -> bool {
                        Assert (st.fAscending);
                        bool ascending = *st.fAscending;
                        // tricky to compare types cuz we have a set of types. And types in those sets have subtypes
                        // If TS is a subtype (more specific type) from T, then treat TS > T
                        auto mapTypeToOrder = [] (Device::DeviceType dt) -> double {
                            switch (dt) {
                                case Device::DeviceType::ePC:
                                    return 1;
                                case Device::DeviceType::eNetworkInfrastructure:
                                    return 2;
                                case Device::DeviceType::eRouter:
                                    return 2.1;
                                case Device::DeviceType::eTablet:
                                    return 3;
                                case Device::DeviceType::ePhone:
                                    return 4;
                                case Device::DeviceType::eMediaPlayer:
                                    return 5;
                                case Device::DeviceType::eSpeaker:
                                    return 5.1;
                                case Device::DeviceType::eTV:
                                    return 5.2;
                                default:
                                    return 99;
                            }
                        };
                        auto mapTypeToOrder2 = [&] (const optional<Set<Device::DeviceType>> dt) -> double {
                            double f = 99;
                            if (dt) {
                                for (const auto& d : *dt) {
                                    f = min (f, mapTypeToOrder (d));
                                }
                            }
                            return f;
                        };
                        return ascending ? (mapTypeToOrder2 (lhs.fTypes) < mapTypeToOrder2 (rhs.fTypes))
                                         : (mapTypeToOrder2 (lhs.fTypes) > mapTypeToOrder2 (rhs.fTypes));
                    });
                } break;
                default: {
                    Throw (ClientErrorException{"missing or invalid By in search specification"_k});
                } break;
            }
        }
    }
    return devices;
}

tuple<Device, Duration> WSImpl::GetDevice (const String& id) const
{
    Debug::TimingTrace                              ttrc{L"WSImpl::GetDevice", 100ms};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    GUID               compareWithID = ClientErrorException::TreatExceptionsAsClientError ([&] () { return GUID{id}; });
    optional<Duration> ttl;
    if (auto d = IntegratedModel::Mgr::sThe.GetDevice (compareWithID, &ttl)) {
        return make_tuple (*d, Memory::ValueOf (ttl));
    }
    Throw (ClientErrorException{"no such id"sv});
}

Sequence<History::DeviceRow> WSImpl::GetDeviceHistory (const String& id) const
{
    Debug::TimingTrace                              ttrc{L"WSImpl::GetDeviceHistory", 100ms};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    GUID rollupID = ClientErrorException::TreatExceptionsAsClientError ([&] () { return GUID{id}; });
    if (auto h = IntegratedModel::Mgr::sThe.GetDeviceHistory (rollupID)) {
        return *h;
    }
    Throw (ClientErrorException{"no such id"sv});
}

void WSImpl::PatchDevice (const String& id, const DataExchange::JSON::Patch::OperationItemsType& patchDoc) const
{
    Debug::TraceContextBumper ctx{"WSImpl::PatchDevice", "id={}, patchDoc={}"_f, id, patchDoc};
    GUID                      objID = ClientErrorException::TreatExceptionsAsClientError ([&] () { return GUID{id}; });
    for (auto op : patchDoc) {
        switch (op.op) {
            case DataExchange::JSON::Patch::OperationType::eAdd: {
                Device::UserOverridesType updateVal =
                    IntegratedModel::Mgr::sThe.GetDeviceUserSettings (objID).value_or (Device::UserOverridesType{});
                if (not op.value) {
                    Throw (ClientErrorException{"JSON-Patch add requires a value"_k});
                }
                if (op.path == "/userOverrides/name"sv) {
                    updateVal.fName = op.value->As<String> ();
                }
                else if (op.path == "/userOverrides/notes"sv) {
                    updateVal.fNotes = op.value->As<String> ();
                }
                else if (op.path == "/userOverrides/tags"sv) {
                    // for now only support replacing the whole array at a time
                    updateVal.fTags =
                        op.value->As<Sequence<VariantValue>> ().Map<Set<String>> ([] (const VariantValue& vv) { return vv.As<String> (); });
                }
                else if (op.path == "/userOverrides/watch"sv) {
                    updateVal.fWatch = op.value->As<bool> () ? optional<bool>{true} : nullopt; // stored only when true
                }
                else if (op.path == "/userOverrides/connection"sv) {
                    updateVal.fConnection = ClientErrorException::TreatExceptionsAsClientError (
                        [&] () { return Device::UserOverridesType::kMapper.ToObject<Device::UserOverridesType::Connection> (*op.value); });
                }
                else {
                    Throw (ClientErrorException{"JSON-Patch add of unsupported op.path"_k});
                }
                if (updateVal.IsNonTrivial ()) {
                    IntegratedModel::Mgr::sThe.SetDeviceUserSettings (objID, updateVal);
                }
                else {
                    IntegratedModel::Mgr::sThe.SetDeviceUserSettings (objID, nullopt);
                }
            } break;
            case DataExchange::JSON::Patch::OperationType::eRemove: {
                Device::UserOverridesType updateVal =
                    IntegratedModel::Mgr::sThe.GetDeviceUserSettings (objID).value_or (Device::UserOverridesType{});
                if (op.path == "/userOverrides/name") {
                    updateVal.fName = optional<String>{};
                }
                else if (op.path == "/userOverrides/notes") {
                    updateVal.fNotes = optional<String>{};
                }
                else if (op.path == L"/userOverrides/tags") {
                    // for now only support replacing the whole array at a time
                    updateVal.fTags = optional<Set<String>>{};
                }
                else if (op.path == "/userOverrides/watch"sv) {
                    updateVal.fWatch = nullopt;
                }
                else if (op.path == "/userOverrides/connection"sv) {
                    updateVal.fConnection = nullopt;
                }
                else {
                    Throw (ClientErrorException{"JSON-Patch remove of unsupported op.path"_k});
                }
                if (updateVal.IsNonTrivial ()) {
                    IntegratedModel::Mgr::sThe.SetDeviceUserSettings (objID, updateVal);
                }
                else {
                    IntegratedModel::Mgr::sThe.SetDeviceUserSettings (objID, nullopt);
                }
            } break;
        }
    }
}

Sequence<String> WSImpl::GetNetworks (const optional<Set<GUID>>& ids) const
{
    Debug::TimingTrace                              ttrc{L"WSImpl::GetNetworks", 100ms};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    if (ids) {
        Sequence<String> result;
        for (auto i : *ids) {
            if (auto n = IntegratedModel::Mgr::sThe.GetNetwork (i)) {
                result += n->fID.ToString ();
            }
            else {
                // should drop on floor or throw? - but if throw whats the point of thie API taking guids and returning guids? Maybe none
            }
        }
        return result;
    }
    else {
        return IntegratedModel::Mgr::sThe.GetNetworks ().Map<Sequence<String>> ([] (const auto& n) { return n.fID.ToString (); });
    }
}

Sequence<BackendApp::WebServices::Network> WSImpl::GetNetworks_Recurse (const optional<Set<GUID>>& ids) const
{
    Debug::TimingTrace                              ttrc{L"WSImpl::GetNetworks_Recurse", 100ms};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    if (ids) {
        Sequence<BackendApp::WebServices::Network> result;
        for (auto i : *ids) {
            if (auto d = IntegratedModel::Mgr::sThe.GetNetwork (i)) {
                result += *d;
            }
            else {
                // should drop on floor or throw?
            }
        }
        return result;
    }
    else {
        return IntegratedModel::Mgr::sThe.GetNetworks ();
    }
}

tuple<Network, Duration> WSImpl::GetNetwork (const String& id) const
{
    Debug::TimingTrace                              ttrc{L"WSImpl::GetNetwork", 100ms};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    GUID               compareWithID = ClientErrorException::TreatExceptionsAsClientError ([&] () { return GUID{id}; });
    optional<Duration> ttl;
    if (auto d = IntegratedModel::Mgr::sThe.GetNetwork (compareWithID, &ttl)) {
        return make_tuple (*d, Memory::ValueOf (ttl));
    }
    Throw (ClientErrorException{"no such id"sv});
}

Sequence<History::NetworkRow> WSImpl::GetNetworkHistory (const String& id) const
{
    Debug::TimingTrace                              ttrc{L"WSImpl::GetNetworkHistory", 100ms};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    GUID rollupID = ClientErrorException::TreatExceptionsAsClientError ([&] () { return GUID{id}; });
    if (auto h = IntegratedModel::Mgr::sThe.GetNetworkHistory (rollupID)) {
        return *h;
    }
    Throw (ClientErrorException{"no such id"sv});
}

void WSImpl::PatchNetwork (const String& id, const DataExchange::JSON::Patch::OperationItemsType& patchDoc) const
{
    Debug::TraceContextBumper ctx{"WSImpl::PatchNetwork", "id={}, patchDoc={}"_f, id, patchDoc};
    GUID                      objID = ClientErrorException::TreatExceptionsAsClientError ([&] () { return GUID{id}; });
    for (auto op : patchDoc) {
        switch (op.op) {
            case DataExchange::JSON::Patch::OperationType::eAdd: {
                Network::UserOverridesType updateVal =
                    IntegratedModel::Mgr::sThe.GetNetworkUserSettings (objID).value_or (Network::UserOverridesType{});
                if (not op.value) {
                    Throw (ClientErrorException{"JSON-Patch add requires a value"_k});
                }
                if (op.path == "/userOverrides/name"sv) {
                    updateVal.fName = op.value->As<String> ();
                }
                else if (op.path == "/userOverrides/notes"sv) {
                    updateVal.fNotes = op.value->As<String> ();
                }
                else if (op.path == "/userOverrides/tags"sv) {
                    // for now only support replacing the whole array at a time
                    updateVal.fTags =
                        op.value->As<Sequence<VariantValue>> ().Map<Set<String>> ([] (const VariantValue& vv) { return vv.As<String> (); });
                }
                else if (op.path == "/userOverrides/aggregateNetworks"sv) {
                    // for now only support replacing the whole array at a time
                    updateVal.fAggregateNetworks = ClientErrorException::TreatExceptionsAsClientError ([&] () {
                        return op.value->As<Sequence<VariantValue>> ().Map<Set<GUID>> (
                            [] (const VariantValue& vv) { return GUID{vv.As<String> ()}; });
                    });
                }
                else if (op.path == "/userOverrides/aggregateGatewayHardwareAddresses"sv) {
                    // for now only support replacing the whole array at a time
                    updateVal.fAggregateGatewayHardwareAddresses =
                        op.value->As<Sequence<VariantValue>> ().Map<Set<String>> ([] (const VariantValue& vv) { return vv.As<String> (); });
                }
                else if (op.path == "/userOverrides/aggregateNetworkInterfaces"sv) {
                    // for now only support replacing the whole array at a time
                    updateVal.fAggregateNetworkInterfaces = ClientErrorException::TreatExceptionsAsClientError ([&] () {
                        return op.value->As<Sequence<VariantValue>> ().Map<Set<GUID>> (
                            [] (const VariantValue& vv) { return GUID{vv.As<String> ()}; });
                    });
                }
                else {
                    Throw (ClientErrorException{"JSON-Patch add of unsupported op.path"_k});
                }
                if (updateVal.IsNonTrivial ()) {
                    IntegratedModel::Mgr::sThe.SetNetworkUserSettings (objID, updateVal);
                }
                else {
                    IntegratedModel::Mgr::sThe.SetNetworkUserSettings (objID, nullopt);
                }
            } break;
            case DataExchange::JSON::Patch::OperationType::eRemove: {
                Network::UserOverridesType updateVal =
                    IntegratedModel::Mgr::sThe.GetNetworkUserSettings (objID).value_or (Network::UserOverridesType{});
                if (op.path == "/userOverrides/name"sv) {
                    updateVal.fName = optional<String>{};
                }
                else if (op.path == "/userOverrides/notes"sv) {
                    updateVal.fNotes = optional<String>{};
                }
                else if (op.path == "/userOverrides/tags"sv) {
                    // for now only support replacing the whole array at a time
                    updateVal.fTags = optional<Set<String>>{};
                }
                else if (op.path == "/userOverrides/aggregateNetworks"sv) {
                    updateVal.fAggregateNetworks = nullopt;
                }
                else if (op.path == "/userOverrides/aggregateGatewayHardwareAddresses"sv) {
                    updateVal.fAggregateGatewayHardwareAddresses = nullopt;
                }
                else if (op.path == "/userOverrides/aggregateNetworkInterfaces"sv) {
                    updateVal.fAggregateNetworkInterfaces = nullopt;
                }
                else {
                    Throw (ClientErrorException{"JSON-Patch remove of unsupported op.path"_k});
                }
                if (updateVal.IsNonTrivial ()) {
                    IntegratedModel::Mgr::sThe.SetNetworkUserSettings (objID, updateVal);
                }
                else {
                    IntegratedModel::Mgr::sThe.SetNetworkUserSettings (objID, nullopt);
                }
            } break;
        }
    }
}

Collection<String> WSImpl::GetNetworkInterfaces () const
{
    Debug::TimingTrace                              ttrc{L"WSImpl::GetNetworkInterfaces_Recurse", 100ms};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    return IntegratedModel::Mgr::sThe.GetNetworkInterfaces ().Map<Collection<String>> (
        [=] (const auto& ni) -> optional<String> { return ni.fID.ToString (); });
}

Collection<BackendApp::WebServices::NetworkInterface> WSImpl::GetNetworkInterfaces_Recurse () const
{
    Debug::TimingTrace                              ttrc{L"WSImpl::GetNetworkInterfaces_Recurse", 100ms};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    return IntegratedModel::Mgr::sThe.GetNetworkInterfaces ();
}

tuple<NetworkInterface, Duration> WSImpl::GetNetworkInterface (const String& id) const
{
    Debug::TimingTrace                              ttrc{L"WSImpl::GetNetworkInterface", 100ms};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    GUID               compareWithID = ClientErrorException::TreatExceptionsAsClientError ([&] () { return GUID{id}; });
    optional<Duration> ttl;
    if (auto ni = IntegratedModel::Mgr::sThe.GetNetworkInterface (compareWithID, &ttl)) {
        return make_tuple (*ni, Memory::ValueOf (ttl));
    }
    Throw (ClientErrorException{"no such id"sv});
}

Sequence<History::NetworkInterfaceRow> WSImpl::GetNetworkInterfaceHistory (const String& id) const
{
    Debug::TimingTrace                              ttrc{L"WSImpl::GetNetworkInterfaceHistory", 100ms};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    GUID rollupID = ClientErrorException::TreatExceptionsAsClientError ([&] () { return GUID{id}; });
    if (auto h = IntegratedModel::Mgr::sThe.GetNetworkInterfaceHistory (rollupID)) {
        return *h;
    }
    Throw (ClientErrorException{"no such id"sv});
}

Sequence<Measurements::Day> WSImpl::GetMeasurements (const optional<Time::Date>& day) const
{
    Debug::TimingTrace                              ttrc{L"WSImpl::GetMeasurements", 100ms};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    return IntegratedModel::Mgr::sThe.GetMeasurementDays (day.value_or (DateTime::NowUTC ().GetDate ()));
}

Sequence<Measurements::Day> WSImpl::GetDeviceMeasurements (const String& id, const optional<Time::Date>& day) const
{
    Debug::TimingTrace                              ttrc{L"WSImpl::GetDeviceMeasurements", 100ms};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    GUID deviceID = ClientErrorException::TreatExceptionsAsClientError ([&] () { return GUID{id}; });
    if (auto r = IntegratedModel::Mgr::sThe.GetDeviceMeasurementDays (deviceID, day.value_or (DateTime::NowUTC ().GetDate ()))) {
        return *r;
    }
    Throw (ClientErrorException{"no such id"sv});
}

Sequence<Measurements::Day> WSImpl::GetNetworkMeasurements (const String& id, const optional<Time::Date>& day) const
{
    Debug::TimingTrace                              ttrc{L"WSImpl::GetNetworkMeasurements", 100ms};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    GUID networkID = ClientErrorException::TreatExceptionsAsClientError ([&] () { return GUID{id}; });
    if (auto r = IntegratedModel::Mgr::sThe.GetNetworkMeasurementDays (networkID, day.value_or (DateTime::NowUTC ().GetDate ()))) {
        return *r;
    }
    Throw (ClientErrorException{"no such id"sv});
}

Sequence<Measurements::Recent> WSImpl::GetRecentMeasurements () const
{
    Debug::TimingTrace                              ttrc{L"WSImpl::GetRecentMeasurements", 100ms};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    return IntegratedModel::Mgr::sThe.GetRecentMeasurements ();
}

Sequence<Measurements::Recent> WSImpl::GetDeviceRecentMeasurements (const String& id) const
{
    Debug::TimingTrace                              ttrc{L"WSImpl::GetDeviceRecentMeasurements", 100ms};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    GUID deviceID = ClientErrorException::TreatExceptionsAsClientError ([&] () { return GUID{id}; });
    if (auto r = IntegratedModel::Mgr::sThe.GetDeviceRecentMeasurements (deviceID)) {
        return *r;
    }
    Throw (ClientErrorException{"no such id"sv});
}

Sequence<Measurements::Recent> WSImpl::GetNetworkRecentMeasurements (const String& id) const
{
    Debug::TimingTrace                              ttrc{L"WSImpl::GetNetworkRecentMeasurements", 100ms};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    GUID networkID = ClientErrorException::TreatExceptionsAsClientError ([&] () { return GUID{id}; });
    if (auto r = IntegratedModel::Mgr::sThe.GetNetworkRecentMeasurements (networkID)) {
        return *r;
    }
    Throw (ClientErrorException{"no such id"sv});
}

Measurements::Health WSImpl::GetNetworkHealth (const String& id) const
{
    Debug::TimingTrace                              ttrc{L"WSImpl::GetNetworkHealth", 100ms};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    GUID networkID = ClientErrorException::TreatExceptionsAsClientError ([&] () { return GUID{id}; });
    if (auto r = IntegratedModel::Mgr::sThe.GetNetworkHealth (networkID)) {
        return *r;
    }
    Throw (ClientErrorException{"no such id"sv});
}

Sequence<Measurements::PastHealth> WSImpl::GetNetworkPastHealth (const String& id, const optional<Time::Date>& day) const
{
    Debug::TimingTrace                              ttrc{L"WSImpl::GetNetworkPastHealth", 100ms};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    GUID networkID = ClientErrorException::TreatExceptionsAsClientError ([&] () { return GUID{id}; });
    if (auto r = IntegratedModel::Mgr::sThe.GetNetworkPastHealth (networkID, day)) {
        return *r;
    }
    Throw (ClientErrorException{"no such id"sv});
}

Sequence<Event> WSImpl::GetEvents (const optional<GUID>& network) const
{
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    return IntegratedModel::Mgr::sThe.GetEvents (network);
}

namespace {
    // Stores what a client sent as the event with this ID, and returns it as stored - or throws, saying what is wrong with it
    Event StoreEvent_ (const GUID& id, Event event)
    {
        constexpr size_t kMaxTextLength = 500;
        event.fID                       = id;
        event.fText                     = event.fText.Trim ();
        event.fWhen                     = event.fWhen.AsUTC ();
        if (event.fText.empty ()) {
            Throw (ClientErrorException{"An event needs a text"sv});
        }
        if (event.fText.length () > kMaxTextLength) {
            Throw (ClientErrorException{"An event's text can be at most {} characters"_f(kMaxTextLength)});
        }
        if (event.fWhen < DateTime{time_t{0}}) { // or missing
            Throw (ClientErrorException{"An event needs the time it happened (when), in 1970 or later"sv});
        }
        if (event.fWhen > DateTime::NowUTC ().AddDays (1)) {
            Throw (ClientErrorException{"An event can be at most a day in the future"sv});
        }
        IntegratedModel::Mgr::sThe.StoreEvent (event);
        return event;
    }

    // The ID of an event there is - or throws, if there is none
    GUID ExistingEventID_ (const String& id)
    {
        GUID eventID = ClientErrorException::TreatExceptionsAsClientError ([&] () { return GUID{id}; });
        if (not IntegratedModel::Mgr::sThe.GetEvents ().Any ([&] (const Event& e) { return e.fID == eventID; })) {
            Throw (IO::Network::HTTP::Exception{IO::Network::HTTP::StatusCodes::kNotFound, "No such event"sv});
        }
        return eventID;
    }
}

Event WSImpl::PostEvent (const Event& event) const
{
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    return StoreEvent_ (GUID::GenerateNew (), event);
}

Event WSImpl::PutEvent (const String& id, const Event& event) const
{
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    return StoreEvent_ (ExistingEventID_ (id), event);
}

void WSImpl::DeleteEvent (const String& id) const
{
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    IntegratedModel::Mgr::sThe.RemoveEvent (ExistingEventID_ (id));
}

Settings WSImpl::GetSettings () const
{
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    return IntegratedModel::Mgr::sThe.GetSettings ();
}

Settings WSImpl::PutSettings (const Settings& settings) const
{
    Debug::TraceContextBumper                       ctx{"WSImpl::PutSettings"};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    if (optional<String> problem = settings.FindProblem ()) {
        Execution::Throw (ClientErrorException{*problem});
    }
    IntegratedModel::Mgr::sThe.SetSettings (settings);
    return IntegratedModel::Mgr::sThe.GetSettings ();
}

InstanceSettings WSImpl::GetInstanceSettings () const
{
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    using Common::AppConfigurationType;
    AppConfigurationType cfg = Common::gAppConfiguration.Get ();
    InstanceSettings     result{
        .fSettingsFile  = Common::GetDataDirectory () / "AppSettings.json",
        .fDataDirectory = Common::GetDataDirectory (),
        .fWebServerPort = cfg.GetHTTPPort (),
    };
    WebServerStatus webServer = fRep_->fGetWebServerStatus ();
    result.fWebServerProblem  = webServer.fWebServerProblem;
    result.fHTTPS             = webServer.fHTTPS;
    using Kind                = InstanceSettings::Database::Kind;
    result.fDatabase.fKind    = holds_alternative<AppConfigurationType::SingleFileJSONStorage> (cfg.fDatabase)  ? Kind::eJSONFile
                                : holds_alternative<AppConfigurationType::DirectoryJSONStorage> (cfg.fDatabase) ? Kind::eJSONDirectory
                                                                                                                : Kind::eSQLite;
    result.fDatabase.fPath    = Common::DB::fileName ();
    if (cfg.fBackupData) {
        // as DBAccess's BackupDB2_ makes it
        filesystem::path f = cfg.fBackupData->fFile.empty () ? filesystem::path{"backup.json"} : cfg.fBackupData->fFile;
        result.fBackupFile = f.is_relative () ? Common::GetDataDirectory () / f : f;
    }
    AppConfigurationType::Logging logging = cfg.fLogging.value_or (AppConfigurationType::Logging{});
    result.fLogging.fToStdOut             = logging.ToStdOut.value_or (AppConfigurationType::Logging::kToStdOut_Default);
    // as Main.cpp chooses the system log
#if qStroika_HasComponent_syslog
    result.fLogging.fToSystemLog = logging.ToSysLog.value_or (AppConfigurationType::Logging::kToSysLog_Default);
#elif qStroika_Platform_Windows
    result.fLogging.fToSystemLog = logging.ToWindowsEventLog.value_or (AppConfigurationType::Logging::kToWindowsEventLog_Default);
#endif
    return result;
}

double WSImpl::Operation_Ping (const String& address) const
{
    Debug::TraceContextBumper                       ctx{"WSImpl::Operation_Ping", "address={}"_f, address};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;

    using namespace Stroika::Foundation::IO::Network;
    using namespace Stroika::Foundation::IO::Network::InternetProtocol;
    using namespace Stroika::Foundation::Time;
    using namespace Stroika::Frameworks;
    using namespace Stroika::Frameworks::NetworkMonitor;

    size_t packetSize = Ping::Options::kDefaultPayloadSize + sizeof (ICMP::V4::PacketHeader); // historically, the app ping has measured this including ICMP packet header, but not ip packet header size
    unsigned int          maxHops     = Ping::Options::kDefaultMaxHops;
    unsigned int          sampleCount = 3;
    static const Duration kInterSampleTime_{"PT0.1S"};

    Ping::Options options{};
    options.fPacketPayloadSize = Ping::Options::kAllowedICMPPayloadSizeRange.Clamp (packetSize - sizeof (ICMP::V4::PacketHeader));
    options.fMaxHops           = maxHops;
    //   options.fSampleInfo                   = Ping::Options::SampleInfo{kInterSampleTime_, sampleCount};

    // write GetHostAddress () function in DNS that throws if not at least one
    auto addrs = DNS::sThe.GetHostAddresses (address, InternetAddress::AddressFamily::V4);
    if (addrs.size () < 1) {
        Throw (Exception{L"no addr"sv});
    }

    NetworkMonitor::Ping::SampleResults t = NetworkMonitor::Ping::Sample (addrs[0], Ping::SampleOptions{kInterSampleTime_, sampleCount}, options);
    if (t.fMedianPingTime) {
        return t.fMedianPingTime->As<double> ();
    }

    return numeric_limits<double>::infinity ();
}

Operations::TraceRouteResults WSImpl::Operation_TraceRoute (const String& address, optional<bool> reverseDNSResults) const
{
    Debug::TraceContextBumper ctx{"WSImpl::Operation_TraceRoute", "address={}, reverseDNSResults={}"_f, address, reverseDNSResults};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;

    using namespace Stroika::Foundation::IO::Network;
    using namespace Stroika::Foundation::IO::Network::InternetProtocol;
    using namespace Stroika::Foundation::Time;
    using namespace Stroika::Frameworks;
    using namespace Stroika::Frameworks::NetworkMonitor;

    bool revDNS = reverseDNSResults.value_or (true);

    size_t packetSize = Ping::Options::kDefaultPayloadSize + sizeof (ICMP::V4::PacketHeader); // historically, the app ping has measured this including ICMP packet header, but not ip packet header size
    unsigned int          maxHops     = Ping::Options::kDefaultMaxHops;
    unsigned int          sampleCount = 3;
    static const Duration kInterSampleTime_{"PT0.1S"};

    Traceroute::Options options{};
    options.fPacketPayloadSize = Ping::Options::kAllowedICMPPayloadSizeRange.Clamp (packetSize - sizeof (ICMP::V4::PacketHeader));
    options.fMaxHops           = maxHops;

    options.fTimeout    = Duration{5.0};
    options.fSampleInfo = Traceroute::Options::SampleInfo{.fInterval = kInterSampleTime_, .fSampleCount = sampleCount};

    // write GetHostAddress () function in DNS that throws if not at least one

    Model::Operations::TraceRouteResults results;

    Sequence<Traceroute::Hop> hops = Traceroute::Run (DNS::sThe.GetHostAddress (address), options);
    // unsigned int              hopIdx{1};
    for (Traceroute::Hop h : hops) {
        String hopName = [=] () {
            String addrStr = h.fAddress.As<String> ();
            if (revDNS) {
                if (auto rdnsName = DNS::sThe.ReverseLookupQuietly (h.fAddress)) {
                    return *rdnsName;
                }
            }
            return addrStr;
        }();
        results.fHops += Operations::TraceRouteResults::Hop{h.fTime, hopName};
        // cout << hopIdx++ << "\t" << h.fTime.PrettyPrint ().AsNarrowSDKString () << "\t" << hopName.AsNarrowSDKString () << endl;
    }

    return results;
}

Time::Duration WSImpl::Operation_DNS_CalculateNegativeLookupTime (optional<unsigned int> samples) const
{
    Debug::TraceContextBumper ctx{Stroika_Foundation_Debug_OptionalizeTraceArgs ("WSImpl::Operation_DNS_CalculateNegativeLookupTime")};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    constexpr unsigned int                          kDefault_Samples = 7;
    unsigned int                                    useSamples       = samples.value_or (kDefault_Samples);
    if (useSamples == 0) {
        Throw (ClientErrorException{"samples must be > 0"sv});
    }
    uniform_int_distribution<mt19937::result_type> allUInt16Distribution{0, numeric_limits<uint32_t>::max ()};
    static mt19937                                 sRng_{std::random_device{}()};
    Sequence<Time::DurationSeconds>                measurements;
    for (unsigned int i = 0; i < useSamples; ++i) {
        String                 randomAddress = Characters::Format ("www.xxxabc{}.com"_f, allUInt16Distribution (sRng_));
        Time::TimePointSeconds startAt       = Time::GetTickCount ();
        IgnoreExceptionsForCall (IO::Network::DNS::sThe.GetHostAddress (randomAddress));
        measurements += Time::GetTickCount () - startAt;
    }
    Assert (measurements.Median ().has_value ());
    return Time::Duration{*measurements.Median ()};
}

Operations::DNSLookupResults WSImpl::Operation_DNS_Lookup (const String& name) const
{
    Debug::TraceContextBumper                       ctx{"WSImpl::Operation_DNS_Lookup", "name={}"_f, name};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    Operations::DNSLookupResults                    result;
    Time::TimePointSeconds                          startAt = Time::GetTickCount ();
    IgnoreExceptionsForCall (result.fResult = Characters::ToString (IO::Network::DNS::sThe.GetHostAddress (name)));
    result.fLookupTime = Time::Duration{Time::GetTickCount () - startAt};
    return result;
}

double WSImpl::Operation_DNS_CalculateScore () const
{
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    // decent estimate of score is (weighted) sum of these numbers - capped at some maximum, and then 1-log of that number (log to skew so mostly sensative to small differences around small numbers and big is big, and 1- to get 1 better score than zero)
    double           totalWeightedTime{};
    constexpr double kNegLookupWeight = 2.5;
    totalWeightedTime += kNegLookupWeight * Operation_DNS_CalculateNegativeLookupTime ({}).As<double> ();
    constexpr double kPosLookupWeight = 25; // much higher than kNegLookupWeight because this is the time for cached entries lookup which will naturally be much smaller
    totalWeightedTime += kPosLookupWeight * (0 + Operation_DNS_Lookup ("www.google.com"sv).fLookupTime.As<double> () +
                                             Operation_DNS_Lookup ("www.amazon.com"sv).fLookupTime.As<double> () +
                                             Operation_DNS_Lookup ("www.youtube.com"sv).fLookupTime.As<double> ());
    Assert (totalWeightedTime >= 0);
    constexpr double kScoreCutOff_               = 10.0;
    constexpr double kShiftAndScaleVerticallyBy_ = 10;
    double           score{(kShiftAndScaleVerticallyBy_ - log (totalWeightedTime / (kScoreCutOff_ / 10))) / kShiftAndScaleVerticallyBy_};

    //DbgTrace (L"totalWeightedTime=%f", totalWeightedTime);
    //DbgTrace (L"log=%f", log (totalWeightedTime / (kScoreCutOff_ / 10)));
    //DbgTrace (L"score=%f", score);

    score = clamp<double> (score, 0, 1);
    Ensure (0 <= score and score <= 1.0);
    return score;
}

DataExchange::VariantValue WSImpl::Operation_Scan_FullRescan (const String& deviceID) const
{
    Debug::TraceContextBumper                       ctx{"WSImpl::Operation_Scan_FullRescan"};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    GUID useDeviceID = ClientErrorException::TreatExceptionsAsClientError ([&] () { return GUID{deviceID}; });
    // @todo if the device has no dynamic device (cuz it hasn't been discovered - yet) - we don't force an attempt to rediscover
    // because Discovery::DevicesMgr doesn't have API for this. Maybe add one --LGP 2022-06-22
    if (auto useDevID = IntegratedModel::Mgr::sThe.GetCorrespondingDynamicDeviceID (useDeviceID)) {
        Discovery::DevicesMgr::sThe.ReScan (*useDevID);
        IntegratedModel::Mgr::sThe.NoteDeviceRescanned ();
        return true;
    }
    return false;
}

DataExchange::VariantValue WSImpl::Operation_Scan_Scan (const String& addr) const
{
    Debug::TraceContextBumper                       ctx{"WSImpl::Operation_Scan_Scan"};
    Common::OperationalStatisticsMgr::ProcessAPICmd statsGather;
    InternetAddress                                 useAddr =
        ClientErrorException::TreatExceptionsAsClientError ([&] () { return IO::Network::DNS::sThe.GetHostAddress (addr); });
    return Discovery::DevicesMgr::sThe.ScanAndReturnReport (useAddr);
}
