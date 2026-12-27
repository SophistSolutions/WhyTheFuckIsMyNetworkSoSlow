/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/Cryptography/Digest/Algorithm/MD5.h"
#include "Stroika/Foundation/Cryptography/Format.h"
#include "Stroika/Foundation/DataExchange/InternetMediaTypeRegistry.h"
#include "Stroika/Foundation/DataExchange/Variant/JSON/Reader.h"
#include "Stroika/Foundation/DataExchange/Variant/JSON/Writer.h"
#include "Stroika/Foundation/Execution/Activity.h"
#include "Stroika/Foundation/Execution/IntervalTimer.h"
#include "Stroika/Foundation/Execution/Logger.h"
#include "Stroika/Foundation/Execution/Module.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/IO/Network/HTTP/ClientErrorException.h"
#include "Stroika/Foundation/IO/Network/HTTP/Exception.h"
#include "Stroika/Foundation/IO/Network/HTTP/Headers.h"
#include "Stroika/Foundation/IO/Network/HTTP/Methods.h"
#include "Stroika/Foundation/Streams/BinaryToText.h"
#include "Stroika/Foundation/Time/Duration.h"

#include "Stroika/Frameworks/WebServer/ConnectionManager.h"
#include "Stroika/Frameworks/WebServer/DefaultFaultInterceptor.h"
#include "Stroika/Frameworks/WebServer/FileSystemRequestHandler.h"
#include "Stroika/Frameworks/WebServer/Router.h"
#include "Stroika/Frameworks/WebService/Server/Basic.h"
#include "Stroika/Frameworks/WebService/Server/ObjectRequestHandler.h"
#include "Stroika/Frameworks/WebService/Server/VariantValue.h"

#include "../Common/AppConfiguration.h"
#include "../Common/OperationalStatistics.h"

#include "AppVersion.h"

#include "../WebServices/WSImpl.h"

#include "HTTPSCertificate.h"
#include "WebServer.h"

using namespace std;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Common;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Memory;
using namespace Stroika::Foundation::IO::Network;

using IO::Network::HTTP::ClientErrorException;
using Stroika::Foundation::Common::GUID;
using Stroika::Foundation::Time::Duration;

using namespace Stroika::Frameworks::WebServer;
using namespace Stroika::Frameworks::WebService;
using namespace Stroika::Frameworks::WebService::Server;
using namespace Stroika::Frameworks::WebService::Server::VariantValue;

using Stroika::Foundation::DataExchange::VariantValue;
using Stroika::Frameworks::WebServer::Request;
using Stroika::Frameworks::WebServer::Response;

using namespace WhyTheFuckIsMyNetworkSoSlow;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices;

using WhyTheFuckIsMyNetworkSoSlow::BackendApp::Common::AppConfigurationType;
using WhyTheFuckIsMyNetworkSoSlow::BackendApp::Common::gAppConfiguration;
using WhyTheFuckIsMyNetworkSoSlow::BackendApp::Common::OperationalStatisticsMgr;

// Configuration object passed to GUI as startup parameters/configuration
namespace {
    struct Config_ {
        optional<String> API_ROOT; // where the API is, if not where the GUI was loaded from

        static inline const ObjectVariantMapper kMapper = [] () {
            ObjectVariantMapper mapper;
            mapper.AddCommonType<optional<String>> ();
            mapper.AddClass<Config_> ({
                {"API_ROOT"sv, &Config_::API_ROOT},
            });
            return mapper;
        }();
    };
    const WebServiceMethodDescription kGUIConfig_{
        "config"sv,
        Set<String>{IO::Network::HTTP::Methods::kGet},
        InternetMediaTypes::kJSON,
        "GUI config"sv,
        Sequence<String>{},
        Sequence<String>{"GUI config."sv},
    };
    Config_ GetConfig_ ()
    {
        return Config_{};
    }
}

namespace {
    const ObjectVariantMapper kSequenceOfGUIDMapper_ = [] () {
        using namespace BackendApp::Common;
        ObjectVariantMapper mapper;
        mapper.AddCommonType<GUID> ();
        mapper.AddCommonType<Set<GUID>> ();
        return mapper;
    }();
}

/*
 ********************************************************************************
 ********************************** WebServer ***********************************
 ********************************************************************************
 */
namespace {
    const ObjectVariantMapper kBasicsMapper_ = [] () {
        ObjectVariantMapper mapper;
        mapper.AddCommonType<Collection<String>> ();
        mapper.AddCommonType<Sequence<String>> ();
        return mapper;
    }();
}

namespace {
    constexpr Activity kContructing_WebServer_{"constructing webserver"sv};
}

namespace {
    constexpr unsigned int kMaxWSConnectionsPerUser_{4};   // empirically derived from looking at chrome --LGP 2021-01-14
    constexpr unsigned int kMaxGUIConnectionssPerUser_{6}; // ''
    constexpr unsigned int kMaxUsersSupported_{5};         // how many simultaneous users to support?
}

namespace {
    const Headers kDefaultResponseHeadersStaticSite_{[] () {
        const String kServerString_ = "Why-The-Fuck-Is-My-Network-So-Slow/"sv + AppVersion::kVersion.AsMajorMinorString ();
        Headers      h;
        h.server = kServerString_;
        //h.cacheControl = HTTP::CacheControl::kMustRevalidatePrivate;
        // h.cacheControl = HTTP::CacheControl{.fCacheability=HTTP::CacheControl::ePublic};
        return h;
    }()};
    CacheControl  mkCacheControlForAPI_ (Duration ttl)
    {
        //auto cc    = HTTP::CacheControl::kMustRevalidatePrivate;
        auto cc    = HTTP::CacheControl{.fCacheability = HTTP::CacheControl::ePrivate};
        cc.fMaxAge = static_cast<uint32_t> (ttl.As<int> ());
        return cc;
    }
}

namespace {
    // the measurement routes' day argument (YYYY-MM-DD, UTC), if given
    optional<Time::Date> DayArgument_ (Message& m)
    {
        Mapping<String, DataExchange::VariantValue> args = PickoutParamValues (m.rwRequest ());
        if (auto o = args.Lookup ("day"sv)) {
            return ClientErrorException::TreatExceptionsAsClientError (
                [&] () { return Time::Date::Parse (o->As<String> (), locale::classic (), String{Time::Date::kISO8601Format}); });
        }
        return nullopt;
    }
}

namespace {
    // the event a request to add or change one sends
    Event EventBody_ (Message& m)
    {
        return ClientErrorException::TreatExceptionsAsClientError (
            [&] () { return Event::kMapper.ToObject<Event> (Variant::JSON::Reader{}.Read (m.rwRequest ().GetBody ())); });
    }
}

namespace {
    const FileSystemRequestHandler::Options kStaticSiteHandlerOptions_{[] () {
        Sequence<pair<RegularExpression, CacheControl>> kFSCacheControlSettings_{
            /*
             *  vite/quasar names each built asset (dist/spa/assets/AboutPage-BBsu2LrN.css, AboutPage-D6hvYwgY.js, ...) by a hash of
             *  its contents: a changed file gets a new name, so a browser can keep each one forever, never asking again.
             */
            {RegularExpression{".*\\bassets\\/.+"sv, eCaseInsensitive}, CacheControl::kImmutable},
            /*
             *  Everything else (index.html, favicon.ico, ...) keeps its name across an upgrade, so a browser checks it before each
             *  use (no-cache: store, but revalidate). That is cheap - Stroika's WebServer gives each response an ETag, and answers
             *  a matching If-None-Match with a 304 and no body - and a reload sees an upgrade at once. A max-age instead lets a
             *  reload soon after an upgrade use the old index.html, which names assets the upgrade removed: a blank page.
             */
            {RegularExpression::kAny, CacheControl{.fCacheability = CacheControl::eNoCache}},
        };
        /*
         *  No fFallbackFile: the UI uses hash routing (html/quasar.config.ts, vueRouterMode: 'hash' - URLs like /#/devices),
         *  so the browser asks the server only for real files, and a missing one is a 404. Answering every unknown path with
         *  index.html is for history routing (URLs like /devices, which a reload asks the server for), as in Stroika's HTMLUI
         *  sample.
         */
        return FileSystemRequestHandler::Options{.fDefaultIndexFileNames = Sequence<filesystem::path>{"index.html"sv},
                                                 .fCacheControlSettings  = kFSCacheControlSettings_};
    }()};
}

class WebServer::Rep_ {
public:
    static const WebServiceMethodDescription kAbout_;
    static const WebServiceMethodDescription kConnections_;
    static const WebServiceMethodDescription kHeathCheck_;
    static const WebServiceMethodDescription kBlob_;
    static const WebServiceMethodDescription kDevices_;
    static const WebServiceMethodDescription kNetworks_;
    static const WebServiceMethodDescription kNetworkInterfaces_;
    static const WebServiceMethodDescription kMeasurements_;
    static const WebServiceMethodDescription kEvents_;
    static const WebServiceMethodDescription kSettings_;
    static const WebServiceMethodDescription kOperations_;

private:
    static constexpr unsigned int kMaxWebServerConcurrentConnections_{kMaxUsersSupported_ * (kMaxWSConnectionsPerUser_ + kMaxGUIConnectionssPerUser_)};
    static constexpr unsigned int kMaxThreads_{kMaxWSConnectionsPerUser_ + kMaxGUIConnectionssPerUser_ + 1}; // handle the BURST quickly of requests at start, but then no need (just reduces startup latency), plus one just in case...

private:
    shared_ptr<IWSAPI>    fWSAPI_;
    const Sequence<Route> fWSRoutes_;
    const Sequence<Route> fStaticRoutes_;

    // The connection managers that are running, and how starting each went. A request can come over http while https's is still
    // starting, or as they are being destroyed: so requests, and the statistics timer, look only here - never at fHTTP_ or fHTTPS_.
    struct Listening_ {
        Sequence<const ConnectionManager*> fConnectionManagers;
        WSImpl::WebServerStatus            fStatus;
    };
    Synchronized<Listening_>    fListening_;
    optional<ConnectionManager> fHTTP_;
    optional<ConnectionManager> fHTTPS_;

    atomic<unsigned int> fActiveCallCnt_{0};
    struct ActiveCallCounter_ {
        ActiveCallCounter_ (Rep_& r)
            : fRep_{r}
        {
            ++r.fActiveCallCnt_;
        }
        ~ActiveCallCounter_ ()
        {
            --fRep_.fActiveCallCnt_;
        }
        Rep_& fRep_;
    };
    IntervalTimer::Adder fStatsIntervalTimerAdder_;

public:
    Rep_ ()
        : fWSAPI_{make_shared<WSImpl> ([this] (const WSImpl::WithWebServerCallbackType& f) { ForEachConnectionManager_ (f); },
                                       [this] () { return fListening_.cget ()->fStatus; })}
        , fWSRoutes_{
              /*
               *  To test this example:
               *      o   Run the service (under the debugger if you wish)
               *      o   curl  http://localhost/ -- to see web GUI
               *      o   curl  http://localhost/api -- to see a list of available web-methods
               */
              Route{
                  "api"_RegEx,
                  DefaultPage_},

              Route{
                  "api/v1/about"_RegEx,
                  ObjectRequestHandler::Factory{{About::kMapper}, [this] () { ActiveCallCounter_ acc{*this}; return fWSAPI_->GetAbout (); }}}



            /**
             * /healthcheck - health check etc
             */
            , Route{"api/v1/healthcheck/?"_RegEx, ObjectRequestHandler::Factory{{HealthStatus::kMapper}, [this] () {
                                                    ActiveCallCounter_ acc{*this};
                                                    return fWSAPI_->healthcheck_GET ();
                                            }}}

            /**
             * /connections - just for debugging - maybe useful - probably wouldn't leave i a real product
             */
            , Route{"api/v1/connections/?"_RegEx, [this] (Message& m) {
                ActiveCallCounter_ acc{*this};
                m.rwResponse ().contentType = InternetMediaTypes::kText_PLAIN;
                m.rwResponse ().writeln ("{"sv);
                m.rwResponse ().writeln ("  \"tickCount\": {},"_f (Time::GetTickCount()));
                m.rwResponse ().writeln ("  \"connections\": ["sv);
                 Sequence<Connection::Stats> connections;
                 ForEachConnectionManager_ ([&] (const ConnectionManager& cm) { connections.AppendAll (cm.connections ()); });
                 // show active first
                 for (auto i : connections.OrderBy ([] (const Connection::Stats& l, const Connection::Stats& r) { return l.fActive > r.fActive; })) {
                    m.rwResponse ().writeln ("    {},"_f(i));
                }
                m.rwResponse ().writeln ("  ]"sv);
                m.rwResponse ().writeln ("}"sv);
             }}

              , Route{
                  "api/v1/blob/(.+)"_RegEx,
                  [this] (Message& m, const String& id) {
                      ActiveCallCounter_                                             acc{*this};
                      tuple<Memory::BLOB, optional<InternetMediaType>> b = fWSAPI_->GetBLOB (id);
                      if (get<1> (b)) {
                          m.rwResponse ().contentType = *get<1> (b);
                      }
                      m.rwResponse ().write (get<0> (b));
                  }},

              Route{
                 "api/v1/devices(/?)"_RegEx,
                  [this] (Message& m) {
                      ActiveCallCounter_                          acc{*this};
                      Mapping<String, DataExchange::VariantValue> args = PickoutParamValues (m.rwRequest ());
                      optional<DeviceSortParameters>              sort;
                      if (auto o = args.Lookup ("sort"sv)) {
                          ClientErrorException::TreatExceptionsAsClientError ([&] () {
                              sort = DeviceSortParameters::kMapper.ToObject<DeviceSortParameters> (
                                  Variant::JSON::Reader{}.Read (o->As<String> ()));
                          });
                      }
                      if (auto o = args.Lookup ("sortBy"sv)) {
                          ClientErrorException::TreatExceptionsAsClientError ([&] () {
                              sort = sort.value_or (DeviceSortParameters{});
                              sort->fSearchTerms +=
                                  DeviceSortParameters::SearchTerm{Stroika::Foundation::Common::kDefaultNames<DeviceSortParameters::SearchTerm::By>.GetValue (
                                      o->As<String> ().As<wstring> (), ClientErrorException{"Invalid argument to query string sortBy"sv})};
                          });
                      }
                      optional<Set<GUID>> ids = nullopt;
                      if (auto o = args.Lookup ("ids"sv)) {
                          ClientErrorException::TreatExceptionsAsClientError ([&] () {
                              ids = kSequenceOfGUIDMapper_.ToObject<Set<GUID>> (Variant::JSON::Reader{}.Read (o->As<String> ()));
                          });
                      }
                      if (args.LookupValue ("recurse"sv, false).As<bool> ()) {
                          WriteResponse (m.rwResponse (), kDevices_, Device::kMapper.FromObject (fWSAPI_->GetDevices_Recurse (ids, sort)));
                      }
                      else {
                          WriteResponse (m.rwResponse (), kDevices_, kBasicsMapper_.FromObject (fWSAPI_->GetDevices (ids, sort)));
                      }
                  }},
              Route{
                  "api/v1/devices/([^/]+)/history"_RegEx,
                  [this] (Message& m, const String& id) {
                      ActiveCallCounter_ acc{*this};
                      WriteResponse (m.rwResponse (), kDevices_, History::kMapper.FromObject (fWSAPI_->GetDeviceHistory (id)));
                  }},
              Route{
                  "api/v1/devices/([^/]+)/measurements/recent"_RegEx,
                  [this] (Message& m, const String& id) {
                      ActiveCallCounter_ acc{*this};
                      WriteResponse (m.rwResponse (), kMeasurements_, Measurements::kMapper.FromObject (fWSAPI_->GetDeviceRecentMeasurements (id)));
                  }},
              Route{
                  "api/v1/devices/([^/]+)/measurements"_RegEx,
                  [this] (Message& m, const String& id) {
                      ActiveCallCounter_ acc{*this};
                      WriteResponse (m.rwResponse (), kMeasurements_,
                                     Measurements::kMapper.FromObject (fWSAPI_->GetDeviceMeasurements (id, DayArgument_ (m))));
                  }},
              Route{
                  "api/v1/devices/(.+)"_RegEx,
                  [this] (Message& m, const String& id) {
                      ActiveCallCounter_ acc{*this};
                      auto [device, ttl]                         = fWSAPI_->GetDevice (id);
                      m.rwResponse ().rwHeaders ().cacheControl = mkCacheControlForAPI_ (ttl);
                      WriteResponse (m.rwResponse (), kDevices_, Device::kMapper.FromObject (device));
                  }},
              Route{
                  IO::Network::HTTP::MethodsRegEx::kPatch,
                "api/v1/devices/(.+)"_RegEx,
                  [this] (Message& m, const String& id) {
                      ActiveCallCounter_ acc{*this};
                      using JSON::Patch::OperationItemsType;
                      fWSAPI_->PatchDevice (id, ClientErrorException::TreatExceptionsAsClientError ([&] () {
                                                return OperationItemsType::kMapper.ToObject<OperationItemsType> (
                                                    Variant::JSON::Reader{}.Read (m.rwRequest ().GetBody ()));
                                            }));
                      m.rwResponse ().status = IO::Network::HTTP::StatusCodes::kNoContent;
                  }},

              Route{
                 "api/v1/network-interfaces(/?)"_RegEx,
                  [this] (Message& m) {
                      ActiveCallCounter_                          acc{*this};
                      Mapping<String, DataExchange::VariantValue> args = PickoutParamValues (m.rwRequest ());
                      if (args.LookupValue ("recurse"sv, false).As<bool> ()) {
                          WriteResponse (m.rwResponse (), kNetworkInterfaces_, NetworkInterface::kMapper.FromObject (fWSAPI_->GetNetworkInterfaces_Recurse ()));
                      }
                      else {
                          WriteResponse (m.rwResponse (), kNetworkInterfaces_, kBasicsMapper_.FromObject (fWSAPI_->GetNetworkInterfaces ()));
                      }
                  }},
              Route{
                  "api/v1/network-interfaces/([^/]+)/history"_RegEx,
                  [this] (Message& m, const String& id) {
                      ActiveCallCounter_ acc{*this};
                      WriteResponse (m.rwResponse (), kNetworkInterfaces_, History::kMapper.FromObject (fWSAPI_->GetNetworkInterfaceHistory (id)));
                  }},
              Route{
                 "api/v1/network-interfaces/(.+)"_RegEx,
                  [this] (Message& m, const String& id) {
                      ActiveCallCounter_ acc{*this};
                      auto [networkInterface, ttl]               = fWSAPI_->GetNetworkInterface (id);
                      m.rwResponse ().rwHeaders ().cacheControl = mkCacheControlForAPI_ (ttl);
                      WriteResponse (m.rwResponse (), kNetworkInterfaces_, NetworkInterface::kMapper.FromObject (networkInterface));
                  }},

              Route{
                 "api/v1/networks(/?)"_RegEx,
                  [this] (Message& m) {
                      ActiveCallCounter_                          acc{*this};
                      Mapping<String, DataExchange::VariantValue> args = PickoutParamValues (m.rwRequest ());
                      optional<Set<GUID>>                         ids  = nullopt;
                      if (auto o = args.Lookup ("ids"sv)) {
                          ClientErrorException::TreatExceptionsAsClientError ([&] () {
                              ids = kSequenceOfGUIDMapper_.ToObject<Set<GUID>> (Variant::JSON::Reader{}.Read (o->As<String> ()));
                          });
                      }
                      if (args.LookupValue ("recurse"sv, false).As<bool> ()) {
                          WriteResponse (m.rwResponse (), kNetworks_, Network::kMapper.FromObject (fWSAPI_->GetNetworks_Recurse (ids)));
                      }
                      else {
                          WriteResponse (m.rwResponse (), kNetworks_, kBasicsMapper_.FromObject (fWSAPI_->GetNetworks (ids)));
                      }
                  }},
              Route{
                  "api/v1/networks/([^/]+)/history"_RegEx,
                  [this] (Message& m, const String& id) {
                      ActiveCallCounter_ acc{*this};
                      WriteResponse (m.rwResponse (), kNetworks_, History::kMapper.FromObject (fWSAPI_->GetNetworkHistory (id)));
                  }},
              Route{
                  "api/v1/networks/([^/]+)/measurements/recent"_RegEx,
                  [this] (Message& m, const String& id) {
                      ActiveCallCounter_ acc{*this};
                      WriteResponse (m.rwResponse (), kMeasurements_, Measurements::kMapper.FromObject (fWSAPI_->GetNetworkRecentMeasurements (id)));
                  }},
              Route{
                  "api/v1/networks/([^/]+)/health"_RegEx,
                  [this] (Message& m, const String& id) {
                      ActiveCallCounter_ acc{*this};
                      WriteResponse (m.rwResponse (), kMeasurements_, Measurements::kMapper.FromObject (fWSAPI_->GetNetworkHealth (id)));
                  }},
              Route{
                  "api/v1/networks/([^/]+)/health/history"_RegEx,
                  [this] (Message& m, const String& id) {
                      ActiveCallCounter_ acc{*this};
                      WriteResponse (m.rwResponse (), kMeasurements_, Measurements::kMapper.FromObject (fWSAPI_->GetNetworkPastHealth (id, DayArgument_ (m))));
                  }},
              Route{
                  "api/v1/networks/([^/]+)/measurements"_RegEx,
                  [this] (Message& m, const String& id) {
                      ActiveCallCounter_ acc{*this};
                      WriteResponse (m.rwResponse (), kMeasurements_,
                                     Measurements::kMapper.FromObject (fWSAPI_->GetNetworkMeasurements (id, DayArgument_ (m))));
                  }},
              Route{
                  "api/v1/networks/(.+)"_RegEx,
                  [this] (Message& m, const String& id) {
                      ActiveCallCounter_ acc{*this};
                      auto [network, ttl]                        = fWSAPI_->GetNetwork (id);
                      m.rwResponse ().rwHeaders ().cacheControl = mkCacheControlForAPI_ (ttl);
                      WriteResponse (m.rwResponse (), kNetworks_, Network::kMapper.FromObject (network));
                  }},
              Route{
                  IO::Network::HTTP::MethodsRegEx::kPatch,
                 "api/v1/networks/(.+)"_RegEx,
                  [this] (Message& m, const String& id) {
                      ActiveCallCounter_ acc{*this};
                      using JSON::Patch::OperationItemsType;
                      fWSAPI_->PatchNetwork (id, ClientErrorException::TreatExceptionsAsClientError ([&] () {
                                                 return OperationItemsType::kMapper.ToObject<OperationItemsType> (
                                                     Variant::JSON::Reader{}.Read (m.rwRequest ().GetBody ()));
                                             }));
                      m.rwResponse ().status = IO::Network::HTTP::StatusCodes::kNoContent;
                  }},

              Route{
                  "api/v1/measurements/recent"_RegEx,
                  [this] (Message& m) {
                      ActiveCallCounter_ acc{*this};
                      WriteResponse (m.rwResponse (), kMeasurements_, Measurements::kMapper.FromObject (fWSAPI_->GetRecentMeasurements ()));
                  }},
              Route{
                  "api/v1/measurements(/?)"_RegEx,
                  [this] (Message& m) {
                      ActiveCallCounter_ acc{*this};
                      WriteResponse (m.rwResponse (), kMeasurements_, Measurements::kMapper.FromObject (fWSAPI_->GetMeasurements (DayArgument_ (m))));
                  }},

              Route{
                  "api/v1/events(/?)"_RegEx,
                  [this] (Message& m) {
                      ActiveCallCounter_ acc{*this};
                      optional<GUID>     network;
                      if (auto o = PickoutParamValues (m.rwRequest ()).Lookup ("network"sv)) {
                          network = ClientErrorException::TreatExceptionsAsClientError ([&] () { return GUID{o->As<String> ()}; });
                      }
                      WriteResponse (m.rwResponse (), kEvents_, Event::kMapper.FromObject (fWSAPI_->GetEvents (network)));
                  }},
              Route{
                  IO::Network::HTTP::MethodsRegEx::kPost,
                  "api/v1/events(/?)"_RegEx,
                  [this] (Message& m) {
                      ActiveCallCounter_ acc{*this};
                      WriteResponse (m.rwResponse (), kEvents_, Event::kMapper.FromObject (fWSAPI_->PostEvent (EventBody_ (m))));
                  }},
              Route{
                  IO::Network::HTTP::MethodsRegEx::kPut,
                  "api/v1/events/([^/]+)"_RegEx,
                  [this] (Message& m, const String& id) {
                      ActiveCallCounter_ acc{*this};
                      WriteResponse (m.rwResponse (), kEvents_, Event::kMapper.FromObject (fWSAPI_->PutEvent (id, EventBody_ (m))));
                  }},
              Route{
                  IO::Network::HTTP::MethodsRegEx::kDelete,
                  "api/v1/events/([^/]+)"_RegEx,
                  [this] (Message& m, const String& id) {
                      ActiveCallCounter_ acc{*this};
                      fWSAPI_->DeleteEvent (id);
                      m.rwResponse ().status = IO::Network::HTTP::StatusCodes::kNoContent;
                  }},

              Route{
                  "api/v1/settings(/?)"_RegEx,
                  [this] (Message& m) {
                      ActiveCallCounter_ acc{*this};
                      WriteResponse (m.rwResponse (), kSettings_, Settings::kMapper.FromObject (fWSAPI_->GetSettings ()));
                  }},
              Route{
                  IO::Network::HTTP::MethodsRegEx::kPut,
                  "api/v1/settings(/?)"_RegEx,
                  [this] (Message& m) {
                      ActiveCallCounter_ acc{*this};
                      Settings           settings = ClientErrorException::TreatExceptionsAsClientError ([&] () {
                          return Settings::kMapper.ToObject<Settings> (Variant::JSON::Reader{}.Read (m.rwRequest ().GetBody ()));
                      });
                      WriteResponse (m.rwResponse (), kSettings_, Settings::kMapper.FromObject (fWSAPI_->PutSettings (settings)));
                  }},
              Route{
                  "api/v1/settings/instance(/?)"_RegEx,
                  [this] (Message& m) {
                      ActiveCallCounter_ acc{*this};
                      WriteResponse (m.rwResponse (), kSettings_, InstanceSettings::kMapper.FromObject (fWSAPI_->GetInstanceSettings ()));
                  }},

              Route{
                  "api/v1/operations/ping"_RegEx,
                  [this] (Message& m) {
                      ActiveCallCounter_                          acc{*this};
                      Mapping<String, DataExchange::VariantValue> args = PickoutParamValues (m.rwRequest ());
                      if (auto address = args.Lookup ("target"sv)) {
                          ExpectedMethod (m.request, kOperations_);
                          WriteResponse (m.rwResponse (), kOperations_, Operations::kMapper.FromObject (fWSAPI_->Operation_Ping (address->As<String> ())));
                      }
                      else {
                          Throw (ClientErrorException{"missing target argument"sv});
                      }
                  }},
              Route{
                  "api/v1/operations/traceroute"_RegEx,
                  [this] (Message& m) {
                      ActiveCallCounter_                          acc{*this};
                      Mapping<String, DataExchange::VariantValue> args = PickoutParamValues (m.rwRequest ());
                      optional<bool>                              reverseDNSResult;
                      if (auto rdr = args.Lookup ("reverse-dns-result"sv)) {
                          reverseDNSResult = rdr->As<bool> ();
                      }
                      if (auto address = args.Lookup ("target"sv)) {
                          ExpectedMethod (m.request, kOperations_);
                          WriteResponse (m.rwResponse (), kOperations_, Operations::kMapper.FromObject (fWSAPI_->Operation_TraceRoute (address->As<String> (), reverseDNSResult)));
                      }
                      else {
                          static const auto kException_ = ClientErrorException{"missing target argument"sv};
                          Throw (kException_);
                      }
                  }},
              Route{
                  "api/v1/operations/dns/calculate-negative-lookup-time"_RegEx,
                  [this] (Message& m) {
                      ActiveCallCounter_ acc{*this};
                      ExpectedMethod (m.request, kOperations_);
                      optional<unsigned int>                      samples;
                      Mapping<String, DataExchange::VariantValue> args = PickoutParamValues (m.rwRequest ());
                      if (auto rdr = args.Lookup ("samples"sv)) {
                          samples = rdr->As<unsigned int> ();
                      }
                      WriteResponse (m.rwResponse (), kOperations_, Operations::kMapper.FromObject (fWSAPI_->Operation_DNS_CalculateNegativeLookupTime (samples)));
                  }},
              Route{
                  "api/v1/operations/dns/lookup"_RegEx,
                  [this] (Message& m) {
                      ActiveCallCounter_ acc{*this};
                      ExpectedMethod (m.request, kOperations_);
                      String                                      name;
                      Mapping<String, DataExchange::VariantValue> args = PickoutParamValues (m.rwRequest ());
                      if (auto rdr = args.Lookup ("name"sv)) {
                          name = rdr->As<String> ();
                      }
                      else {
                          static const auto kException_ = ClientErrorException{"missing name argument"sv};
                          Throw (kException_);
                      }
                      WriteResponse (m.rwResponse (), kOperations_, Operations::kMapper.FromObject (fWSAPI_->Operation_DNS_Lookup (name)));
                  }},
              Route{
                 "api/v1/operations/dns/calculate-score"_RegEx,
                  [this] (Message& m) {
                      ActiveCallCounter_ acc{*this};
                      ExpectedMethod (m.request, kOperations_);
                      WriteResponse (m.rwResponse (), kOperations_, Operations::kMapper.FromObject (fWSAPI_->Operation_DNS_CalculateScore ()));
                  }},
              Route{
                  "api/v1/operations/scan/FullRescan"_RegEx,
                  [this] (Message& m) {
                      ActiveCallCounter_                          acc{*this};
                      Mapping<String, DataExchange::VariantValue> args = PickoutParamValues (m.rwRequest ());
                      ExpectedMethod (m.request, kOperations_);
                      if (auto rdr = args.Lookup ("deviceID"sv)) {
                          WriteResponse (m.rwResponse (), kOperations_, Operations::kMapper.FromObject (fWSAPI_->Operation_Scan_FullRescan (rdr->As<String> ())));
                      }
                      else {
                          static const auto kException_ = ClientErrorException{"missing deviceID argument"sv};
                          Throw (kException_);
                      }
                  }},
              Route{
                  "api/v1/operations/scan/Scan"_RegEx,
                  [this] (Message& m) {
                      ActiveCallCounter_                          acc{*this};
                      Mapping<String, DataExchange::VariantValue> args = PickoutParamValues (m.rwRequest ());
                      ExpectedMethod (m.request, kOperations_);
                      if (auto rdr = args.Lookup ("addr"sv)) {
                          WriteResponse (m.rwResponse (), kOperations_, Operations::kMapper.FromObject (fWSAPI_->Operation_Scan_Scan (rdr->As<String> ())));
                      }
                      else {
                          static const auto kException_ = ClientErrorException{"missing addr argument"sv};
                          Throw (kException_);
                      }
                  }},
          }
        , fStaticRoutes_{
              Route{"config.json"_RegEx, ObjectRequestHandler::Factory{{Config_::kMapper}, [=] () { return GetConfig_ (); }}},
              Route{RegularExpression::kAny, FileSystemRequestHandler{GetEXEDir () / "html"sv, kStaticSiteHandlerOptions_}},
          }
        , fStatsIntervalTimerAdder_{[this] () {
                                   Debug::TraceContextBumper ctx{"webserver status gather TIMER HANDLER"}; // to debug https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/78
                                   OperationalStatisticsMgr::sThe.RecordActiveRunningTasksCount (fActiveCallCnt_);
                                   size_t openConnections{};
                                   size_t activeConnections{};
                                   ForEachConnectionManager_ ([&] (const ConnectionManager& cm) {
                                       ConnectionManager::Statistics::ConnectionStatistics s = cm.statistics ().fConnections;
                                       openConnections += s.fNumberOfOpenConnections;
                                       activeConnections += s.fNumberOfActiveConnections;
                                   });
                                   OperationalStatisticsMgr::sThe.RecordOpenConnectionCount (openConnections);
                                   OperationalStatisticsMgr::sThe.RecordProcessingConnectionCount (activeConnections);
                               },
                               15s, IntervalTimer::Adder::eRunImmediately}
    {
        StartListening_ ();
    }
    ~Rep_ ()
    {
        fListening_.rwget ()->fConnectionManagers.clear (); // waits for any ForEachConnectionManager_ using them
    }
    /*
     *  Listen for http and for https, each on its port (AppSettings), and start answering. If one of them cannot - its port is taken,
     *  e.g. - that is logged, and WTF runs with the other: this throws only if neither can.
     */
    void StartListening_ ()
    {
        const AppConfigurationType config = gAppConfiguration.Get ();
        exception_ptr              httpProblem;
        try {
            StartListening_ (&fHTTP_, config.GetHTTPPort (), nullopt);
        }
        catch (const Thread::AbortException&) {
            ReThrow ();
        }
        catch (...) {
            httpProblem = current_exception ();
            Logger::sThe.Log (Logger::eError, "Not answering http: {}"_f, httpProblem);
            fListening_.rwget ()->fStatus.fWebServerProblem = Characters::ToString (httpProblem);
        }
        try {
            if (optional<PortType> port = config.GetHTTPSPort ()) {
                fListening_.rwget ()->fStatus.fHTTPS               = InstanceSettings::HTTPS{.fPort = *port};
                HTTPSCertificate certificate                       = HTTPSCertificate::Get ();
                fListening_.rwget ()->fStatus.fHTTPS->fCertificate = InstanceSettings::HTTPS::Certificate{
                    .fFile = certificate.fFile, .fMadeByWTF = certificate.fMadeByWTF, .fExpires = certificate.fExpires};
                StartListening_ (&fHTTPS_, *port, certificate.fTLS);
            }
        }
        catch (const Thread::AbortException&) {
            ReThrow ();
        }
        catch (...) {
            Logger::sThe.Log (Logger::eError, "Not answering https: {}"_f, current_exception ());
            auto lock = fListening_.rwget ();
            if (not lock->fStatus.fHTTPS) {
                lock->fStatus.fHTTPS = InstanceSettings::HTTPS{};
            }
            lock->fStatus.fHTTPS->fProblem = Characters::ToString (current_exception ());
        }
        if (not fHTTP_ and not fHTTPS_) {
            rethrow_exception (httpProblem);
        }
    }
    void StartListening_ (optional<ConnectionManager>* connectionManager, PortType port, const optional<Cryptography::SSL::ServerContext::Options>& tls)
    {
        using Stroika::Frameworks::WebServer::DefaultFaultInterceptor;
        DeclareActivity activity{&kContructing_WebServer_};
        connectionManager->emplace (SocketAddresses (InternetAddresses_Any (), port), fWSRoutes_ + fStaticRoutes_,
                                    ConnectionManager::Options{.fMaxConnections                    = kMaxWebServerConcurrentConnections_,
                                                               .fMaxConcurrentlyHandledConnections = kMaxThreads_,
                                                               .fDefaultResponseHeaders            = kDefaultResponseHeadersStaticSite_,
                                                               .fCollectStatistics                 = true,
                                                               .fTLS                               = tls});
        DefaultFaultInterceptor defaultHandler;
        (*connectionManager)->defaultFaultInterceptor = DefaultFaultInterceptor{[defaultHandler] (Message& m, const exception_ptr& e) {
            // Unsure if we should bother recording 404s
            DbgTrace ("faulting on request {}"_f, Characters::ToString (m.request ()));
            if (m.request ().url ().GetPath ().StartsWith ("/api"sv, CompareOptions::eCaseInsensitive)) {
                OperationalStatisticsMgr::ProcessAPICmd::NoteError ();
            }
            defaultHandler.HandleFault (m, e);
        }};
        fListening_.rwget ()->fConnectionManagers += &**connectionManager;
        Logger::sThe.Log (Logger::eInfo, "Started WebServices ({}) on {}"_f, tls ? "https"sv : "http"sv, (*connectionManager)->bindings ());
    }
    // Call f with each connection manager that is running
    void ForEachConnectionManager_ (const WSImpl::WithWebServerCallbackType& f) const
    {
        auto lock = fListening_.cget (); // so none is destroyed while f uses it
        for (const ConnectionManager* cm : lock->fConnectionManagers) {
            f (*cm);
        }
    }
    static void DefaultPage_ ([[maybe_unused]] Request& request, Response& response)
    {
        WriteDocsPage (response,
                       Sequence<WebServiceMethodDescription>{
                           kAbout_,
                           kConnections_,
                           kHeathCheck_,
                           kBlob_,
                           kDevices_,
                           kNetworkInterfaces_,
                           kNetworks_,
                           kMeasurements_,
                           kEvents_,
                           kSettings_,
                           kOperations_,
                       },
                       DocsOptions{"Web Methods"sv});
    }
};

const WebServiceMethodDescription WebServer::Rep_::kAbout_{
    "api/v1/about"sv,
    Set<String>{IO::Network::HTTP::Methods::kGet},
    InternetMediaTypes::kJSON,
    "Data about the WTF application, version etc"sv,
    Sequence<String>{
        "curl http://localhost/api/v1/about"sv,
    },
    Sequence<String>{"Fetch the component versions, etc."sv},
};
const WebServiceMethodDescription WebServer::Rep_::kConnections_{
    "api/v1/connections"sv,
    Set<String>{HTTP::Methods::kGet},
    InternetMediaTypes::kText_PLAIN,
    "debugging dump of connections internals"sv,
    Sequence<String>{
        "curl {{ShowAsExternalURI}}/api/v1/connections"sv,
    },
    Sequence<String>{"Fetch the webservers connections list."sv},
};
const WebServiceMethodDescription WebServer::Rep_::kHeathCheck_{
    "api/v1/healthcheck"sv,
    Set<String>{HTTP::Methods::kGet},
    InternetMediaTypes::kJSON,
    "Data about the Sample HTMLUI server health"sv,
    Sequence<String>{
        "curl {{ShowAsExternalURI}}/api/v1/healthcheck"sv,
    },
    Sequence<String>{"Fetch the app health status."sv},
};
const WebServiceMethodDescription WebServer::Rep_::kBlob_{
    "api/v1/blob"sv,
    Set<String>{IO::Network::HTTP::Methods::kGet},
    nullopt,
    "BLOBs (and their associated media type) generally sourced from other computers, but cached here so they will be available when those other computers are not (like icons from SSDP)"sv,
    Sequence<String>{
        "curl http://localhost/api/v1/blob/{ID}"sv,
    },
    Sequence<String>{"Fetch the blob by value (generally these links appear in GET /devices/{x} etc output)."sv},
};
const WebServiceMethodDescription WebServer::Rep_::kDevices_{
    "api/v1/devices"sv,
    Set<String>{IO::Network::HTTP::Methods::kGet, IO::Network::HTTP::Methods::kPatch},
    InternetMediaTypes::kJSON,
    {},
    Sequence<String>{
        "curl http://localhost/api/v1/devices"sv, "curl http://localhost/api/v1/devices?recurse=true"sv,
        "curl 'http://localhost/api/v1/devices?recurse=true&sort=%7b\"searchTerms\":[%7b\"by\":\"Address\"%7d],\"compareNetwork\":\"192.168.244.0/24\"%7d'"sv,
        "curl 'http://localhost/api/v1/devices?recurse=true&sort={\"searchTerms\":[{\"by\":\"Address\"},{\"by\":\"Priority\"}],\"compareNetwork\":\"192.168.244.0/24\"}'"sv,
        "curl http://localhost/api/v1/devices?recurse=true&sortBy=Address&sortCompareNetwork=192.168.244.0/24"sv,
        "curl http://localhost/api/v1/devices/60c59f9c-9a69-c89e-9d99-99c7976869c5"sv,
        "curl http://localhost/api/v1/devices/60c59f9c-9a69-c89e-9d99-99c7976869c5/history"sv, "curl -v -X PATCH --output - -H \"Content-Type: application/json\" -d '[{\"op\":\"add\",\"path\":\"/userOverrides/name\",\"value\":\"PROTY\"}]' http://localhost/api/v1/devices/a1fe525c-6bb7-271a-0f57-70d50f889dd3", "curl -v -X PATCH --output - -H \"Content-Type: application/json\" -d '[{\"op\":\"add\",\"path\":\"/userOverrides/notes\",\"value\":\"## Note1\\n##Note2\"}]' http://localhost/api/v1/devices/a1fe525c-6bb7-271a-0f57-70d50f889dd3", "curl -v -X PATCH --output - -H \"Content-Type: application/json\" -d '[{\"op\":\"add\",\"path\":\"/userOverrides/tags\",\"value\":[\"tag1\",\"tag2\"]}]' http://localhost/api/v1/devices/a1fe525c-6bb7-271a-0f57-70d50f889dd3",
        "curl -v -X PATCH --output - -H \"Content-Type: application/json\" -d '[{\"op\":\"remove\",\"path\":\"/userOverrides/tags\"}]' "
        "http://localhost/api/v1/devices/a1fe525c-6bb7-271a-0f57-70d50f889dd3",
        "curl -v -X PATCH --output - -H \"Content-Type: application/json\" -d "
        "'[{\"op\":\"add\",\"path\":\"/userOverrides/watch\",\"value\":true}]' "
        "http://localhost/api/v1/devices/a1fe525c-6bb7-271a-0f57-70d50f889dd3",
        "curl -v -X PATCH --output - -H \"Content-Type: application/json\" -d "
        "'[{\"op\":\"add\",\"path\":\"/userOverrides/connection\",\"value\":\"Wi-Fi\"}]' "
        "http://localhost/api/v1/devices/a1fe525c-6bb7-271a-0f57-70d50f889dd3"},
    Sequence<String>{
        "Fetch the list of known devices for the currently connected network. By default, this list is sorted so the most interesting devices come first (like the machine this WTF agent runs on is first)"sv,
        "query-string: sort={[by: Address|Priority|Name|Type, ascending: true|false]+, compareNetwork?: CIDR|network-id}; sort=ARG is JSON encoded SearchTerm={by: string, ascending?: bool}, {searchTerms: SearchTerm[], compareNetwork: string}"sv,
        "query-string: sortBy=Address|Priority|Name|Type sortAscending=true|false (requires sortBy); both are aliases for sort=...)"sv,
        "query-string: ids=[a,b,c] - optional - if omitted returns all)"sv,
        "Note: sorts are stable, so they can be combined one after the other. To get a GroupBy, just do the grouping as the final 'sort'."sv,
        "GET /devices/{ID}/history: the snapshots rolled into that device, most recently seen first - each the device as one "
        "observer (a WTF agent) saw it in one run, with when; the networks and interfaces it names are rollups"sv,
        "For PATCH API, only supported operations are 'add /userSettings/name' and 'delete /userSettings/name' (and /userSettings/tags, /userSettings/notes)"sv,
        "PATCH /userOverrides/watch: true probes the device with every measurement burst, at the addresses it has now (its "
        "series are then among its measurements); remove, or false, stops that"sv,
        "PATCH /userOverrides/connection: how the device is on the network - Wired, Wi-Fi, Both or Access-Point; remove leaves "
        "it to WTF to guess"sv},
};
const WebServiceMethodDescription WebServer::Rep_::kNetworks_{
    "api/v1/networks"sv,
    Set<String>{IO::Network::HTTP::Methods::kGet},
    InternetMediaTypes::kJSON,
    {},
    Sequence<String>{
        "curl http://localhost/api/v1/networks"sv, "curl http://localhost/api/v1/networks?recurse=true"sv, "curl http://localhost/api/v1/networks/{ID}"sv,
        "curl http://localhost/api/v1/networks/{ID}/history"sv, "curl -v -X PATCH --output - -H \"Content-Type: application/json\" -d '[{\"op\":\"add\",\"path\":\"/userOverrides/name\",\"value\":\"34churchst\"}]' http://localhost/api/v1/networks/d4a16729-ba16-5c2f-6187-0925a2f7025d", "curl -v -X PATCH --output - -H \"Content-Type: application/json\" -d '[{\"op\":\"add\",\"path\":\"/userOverrides/notes\",\"value\":\"## Note1\\n##Note2\"}]' http://localhost/api/v1/networks/d4a16729-ba16-5c2f-6187-0925a2f7025d", "curl -v -X PATCH --output - -H \"Content-Type: application/json\" -d '[{\"op\":\"add\",\"path\":\"/userOverrides/tags\",\"value\":[\"tag1\",\"tag2\"]}]' http://localhost/api/v1/networks/d4a16729-ba16-5c2f-6187-0925a2f7025d", "curl -v -X PATCH --output - -H \"Content-Type: application/json\" -d '[{\"op\":\"remove\",\"path\":\"/userOverrides/tags\"}]' http://localhost/api/v1/networks/d4a16729-ba16-5c2f-6187-0925a2f7025d", "curl -v -X PATCH --output - -H \"Content-Type: application/json\" -d '[{\"op\":\"add\",\"path\":\"/userOverrides/aggregateNetworks\",\"value\":[\"449b7f39-0cba-6cf6-dc7d-1b1998566098\",\"27ea14ab-04c8-e8f5-ddff-a3bd24503497\"]}]' http://localhost/api/v1/networks/4b0103ed-5dfc-8639-0fb4-7dbcd62fb9fb",
        "curl -v -X PATCH --output - -H \"Content-Type: application/json\" -d "
        "'[{\"op\":\"remove\",\"path\":\"/userOverrides/aggregateNetworks\"}]' "
        "http://localhost/api/v1/networks/4b0103ed-5dfc-8639-0fb4-7dbcd62fb9fb",
        "curl -v -X PATCH --output - -H \"Content-Type: application/json\" -d "
        "'[{\"op\":\"add\",\"path\":\"/userOverrides/aggregateGatewayHardwareAddresses\",\"value\":[\"70:97:41:94:1a:00\"]}]' "
        "http://localhost/api/v1/networks/d4a16729-ba16-5c2f-6187-0925a2f7025d",
        "curl -v -X PATCH --output - -H \"Content-Type: application/json\" -d "
        "'[{\"op\":\"remove\",\"path\":\"/userOverrides/aggregateGatewayHardwareAddresses\"}]' "
        "http://localhost/api/v1/networks/d4a16729-ba16-5c2f-6187-0925a2f7025d",
        "curl -v -X PATCH --output - -H \"Content-Type: application/json\" -d "
        "'[{\"op\":\"add\",\"path\":\"/userOverrides/aggregateNetworkInterfaces\",\"value\":[\"9da26b0d-0ff5-8e69-5610-c4fe39f84794\"]}]' "
        "http://localhost/api/v1/networks/a4fbd565-cea8-3885-8393-2d7ac6954457"},
    Sequence<String>{"Fetch the list of known Networks."sv, "query-string: ids=[a,b,c] - optional - if omitted returns all)"sv,
                     "@todo - in the future - add support for parameters to this fetch - which can be used to filter/subset etc"sv,
                     "For PATCH API, only supported operations are 'add /userSettings/name' and 'delete /userSettings/name' (and /userSettings/tags, /userSettings/notes)"sv,
                     "PATCH /userOverrides/aggregateNetworks merges the networks with those IDs into this one: their IDs then name it"sv,
                     "PATCH /userOverrides/aggregateNetworkInterfaces (network interface IDs) merges into this one each network seen only through those interfaces"sv,
                     "GET /networks/{ID}/history: as GET /devices/{ID}/history, for a network"sv},
};
const WebServiceMethodDescription WebServer::Rep_::kNetworkInterfaces_{
    "api/v1/network-interfaces"sv,
    Set<String>{IO::Network::HTTP::Methods::kGet},
    InternetMediaTypes::kJSON,
    {},
    Sequence<String>{"curl http://localhost/api/v1/network-interfaces", "curl http://localhost/api/v1/network-interfaces?recurse=true"sv,
                     "curl http://localhost/api/v1/network-interfaces/{ID}/history"sv},
    Sequence<String>{"Fetch the list of known Network Interfaces."sv, "[recurse=true|false]?"sv,
                     "GET /network-interfaces/{ID}/history: as GET /devices/{ID}/history, for an interface: its when is its devices'"sv},
};
const WebServiceMethodDescription WebServer::Rep_::kMeasurements_{
    "api/v1/measurements"sv,
    Set<String>{IO::Network::HTTP::Methods::kGet},
    InternetMediaTypes::kJSON,
    {},
    Sequence<String>{"curl http://localhost/api/v1/measurements"sv, "curl http://localhost/api/v1/measurements?day=2026-12-07"sv,
                     "curl http://localhost/api/v1/devices/{ID}/measurements?day=2026-12-07"sv, "curl http://localhost/api/v1/networks/{ID}/measurements?day=2026-12-07"sv,
                     "curl http://localhost/api/v1/measurements/recent"sv, "curl http://localhost/api/v1/devices/{ID}/measurements/recent"sv,
                     "curl http://localhost/api/v1/networks/{ID}/health"sv, "curl http://localhost/api/v1/networks/{ID}/health/history"sv,
                     "curl http://localhost/api/v1/networks/{ID}/health/history?day=2026-12-07"sv},
    Sequence<String>{
        "Fetch one day's measurements (UTC): a document per series and interval length - what it measures (its kind, the network as seen, its target), and its intervals' values by column (5-minute intervals, unless the settings say otherwise), the Nth the interval starting N intervals after midnight UTC; null where none was measured. Round-trip times, and the times of DNS lookups (kind DNS: of made-up names, which no cache knows; DNS-Popular: of names many use), are in milliseconds."sv,
        "devices/{ID}/measurements: those of the series measuring that device - probing it, and for this host's device, what is read from its OS (Wi-Fi, traffic) and its DNS lookups. networks/{ID}/measurements: those of the series measured on that network. Rollup decides which device or network a series belongs to."sv,
        "[day=YYYY-MM-DD]? - today (UTC) if omitted"sv,
        "measurements/recent (and devices/{ID}/measurements/recent, networks/{ID}/measurements/recent): each series' samples of the "
        "last hour - each probe's round-trip time, each value read from the OS - by column, oldest first: the Nth taken "
        "seconds[N] after start, its value values[N] (null where not answered). Kept in memory, so none from before WTF started"sv,
        "networks/{ID}/health: how that network is doing now - its hops on the way out (Gateway, ISP, Internet, in that order), "
        "then DNS, and each device watched on it (watchedDevices), each judged from its probes of the last 15 minutes: status (None, "
        "Normal, Slow, Bad, Down), roundTrip (ms, the median answered), lossPercent, roundTripTrouble and lossTrouble (Slow or "
        "Bad: how bad each of those two is by itself, missing if it is not - the status is the worse of them), usual (ms, its "
        "round trip in the best quarter of the hours of the last two weeks, once there is a day of them), soFar (ms, the same "
        "before that, from its first hour on), and the slowAbove and badAbove its round trip was judged by - badAbove is fixed, "
        "slowAbove from usual or soFar; without either, the same as badAbove. A hop's status "
        "is as it bears on the traffic out: Normal if a hop past it is, unless its own round trip is bad and none past it is much "
        "shorter. publicHosts: each public host judged by itself; the Internet hop is Slow or Bad if more than half of those "
        "answering are, Down if none answers, and its figures are those of the hosts that make it so. "
        "status and troubleAt: the nearest hop not Normal - where any trouble starts"sv,
        "networks/{ID}/health/history: the same for each quarter of an hour (when) of the last 24 hours - or of day (UTC), if given - "
        "oldest first: judged by the same usuals, those of now, but from the stored intervals' averages. One in which nothing was measured "
        "is left out; for the first minutes "
        "after WTF starts, till it has gathered the usuals, all are"sv},
};
const WebServiceMethodDescription WebServer::Rep_::kEvents_{
    "api/v1/events"sv,
    Set<String>{IO::Network::HTTP::Methods::kGet, IO::Network::HTTP::Methods::kPost, IO::Network::HTTP::Methods::kPut, IO::Network::HTTP::Methods::kDelete},
    InternetMediaTypes::kJSON,
    {},
    Sequence<String>{
        "curl http://localhost/api/v1/events"sv,
        "curl http://localhost/api/v1/events?network={ID}"sv,
        "curl -X POST -H \"Content-Type: application/json\" -d '{\"when\":\"2026-12-26T22:32:00Z\",\"text\":\"Turned off the 3 AM restart\"}' http://localhost/api/v1/events"sv,
        "curl -X PUT -H \"Content-Type: application/json\" -d '{\"when\":\"2026-12-26T22:40:00Z\",\"text\":\"Turned off the 3 AM restart\"}' http://localhost/api/v1/events/{ID}"sv,
        "curl -X DELETE http://localhost/api/v1/events/{ID}"sv,
    },
    Sequence<String>{
        "Things the user says happened, which may matter to how the network does: the UI marks them on its strips"sv,
        "GET /events: oldest first. query-string: network=ID - optional - only those about that network, or about all"sv,
        "POST /events adds one, and PUT /events/{ID} replaces one: when it happened (ISO 8601, at most a day in the future), its text (at "
        "most 500 characters), the ID of the network it is about - missing if it is about all - and learnUsualAgain: true to have what "
        "is usual (/networks/{ID}/health) learned again from then on. Both return it as stored; 400 says what is wrong with it"sv,
        "DELETE /events/{ID} removes one. For an ID there is no event with, DELETE and PUT answer 404"sv,
    },
};
const WebServiceMethodDescription WebServer::Rep_::kSettings_{
    "api/v1/settings"sv,
    Set<String>{IO::Network::HTTP::Methods::kGet, IO::Network::HTTP::Methods::kPut},
    InternetMediaTypes::kJSON,
    {},
    Sequence<String>{
        "curl http://localhost/api/v1/settings"sv,
        "curl -X PUT -H \"Content-Type: application/json\" -d '{\"measurements\":{\"intervalMinutes\":10}}' http://localhost/api/v1/settings"sv,
        "curl http://localhost/api/v1/settings/instance"sv,
    },
    Sequence<String>{
        "GET /settings: the settings kept in the database - what to measure, and how often; the defaults if none are stored. "
        "publicHosts: the user's own, pinged besides the three WTF chooses - or instead, if automaticPublicHosts is false"sv,
        "PUT /settings: replaces them all (a field left out takes its default), and returns them as stored; 400 says what is "
        "wrong with settings that cannot be used"sv,
        "GET /settings/instance: this WTF agent's settings, from AppSettings.json - its ports, database, backup and logging. "
        "Read-only: to change one, edit that file and restart WTF. webServerProblem (for http) and https.problem say why WTF is "
        "not answering on that port - missing if it is"sv,
    },
};
const WebServiceMethodDescription WebServer::Rep_::kOperations_{
    "api/v1/operations"sv,
    Set<String>{IO::Network::HTTP::Methods::kGet},
    InternetMediaTypes::kJSON,
    {},
    Sequence<String>{
        "curl http://localhost/api/v1/operations/ping?target=www.google.com"sv,
        "curl http://localhost/api/v1/operations/traceroute?target=www.sophists.com"sv,
        "curl http://localhost/api/v1/operations/dns/calculate-negative-lookup-time"sv,
        "curl http://localhost/api/v1/operations/dns/lookup?name=www.youtube.com"sv,
        "curl http://localhost/api/v1/operations/dns/calculate-score"sv,
        "curl http://localhost/api/v1/operations/scan/FullRescan?deviceID=ID"sv,
        "curl http://localhost/api/v1/operations/scan/Scan?addr=hostOrIPAddr"sv,
    },
    Sequence<String>{
        "perform a wide variety of operations - mostly for debugging for now but may stay around."sv,
        "/operations/ping?target=address; (address can be ipv4, ipv6 address, or dnsname)"sv,
        "/operations/traceroute?target=address[&reverse-dns-result=bool]?; (address can be ipv4, ipv6 address, or dnsname)"sv,
        "/operations/dns/calculate-negative-lookup-time[&samples=uint]?"sv,
        "/operations/dns/lookup[&name=string]"sv,
        "/operations/dns/calculate-score; returns number 0 (worst) to 1.0 (best)"sv,
        "/operations/scan/FullRescan?deviceID=ID; pings deviceID 20 times (its details' pings, where WTF is on a wire), clears its found ports, and scans its ports again, all before returning: up to a minute or two. Returns false if it could not: WTF has not seen the device since it started"sv,
        "/operations/scan/Scan?addr=hostOrIPAddr; doesn't affect internal structures, and just runs scan process on given IP and returns result"sv,
    },
};

WebServer::WebServer ()
    : fRep_{make_shared<Rep_> ()}
{
}
