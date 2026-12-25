/*
* Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
*/
#include "Stroika/Frameworks/StroikaPreComp.h"

#include "Stroika/Foundation/Cache/Memoizer.h"
#include "Stroika/Foundation/Cache/TimedCache.h"
#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/DataExchange/Variant/JSON/Reader.h"
#include "Stroika/Foundation/IO/Network/Transfer/Connection.h"

#include "GeoLocAndISPLookup.h"

using namespace std;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Cache;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;

using DataExchange::VariantValue;
using IO::Network::URI;

using namespace WhyTheFuckIsMyNetworkSoSlow;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::Common;

// Comment this in to turn on aggressive noisy DbgTrace in this module
//#define USE_NOISY_TRACE_IN_THIS_MODULE_ 1

namespace {
    String NormalizeISPName_ (const String& ispName)
    {
        if (ispName.Contains ("d/b/a Verizon"_k)) {
            return "Verizon"_k;
        }
        return ispName;
    }
    optional<String> NormalizeISPName_ (const optional<String>& ispName)
    {
        return ispName.has_value () ? NormalizeISPName_ (*ispName) : optional<String>{};
    }
}

/*
 ********************************************************************************
 ******************* BackendApp::Common::GEOLocAndISPLookup *********************
 ********************************************************************************
 */
#if qCompilerAndStdLib_template_template_argument_as_different_template_paramters_Buggy
namespace {
    template <typename T1, typename T2>
    using CACHE_BWA_ = Cache::SynchronizedTimedCache<T1, T2>;
}
#endif
optional<tuple<GEOLocationInformation, InternetServiceProvider>> BackendApp::Common::GEOLocAndISPLookup (InternetAddress ia)
{
    /*
     *  Could fetch from https://ipstack.com/documentation but required signup for account.
     *
     *  Instead - for now - went with:
     *          http://ip-api.com/docs/api:json
     *          EXAMPLE: http://ip-api.com/json/108.49.190.49
     */
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    Debug::TraceContextBumper ctx{"GEOLocAndISPLookup"};
#endif
    constexpr Time::DurationSeconds kInfoTimeoutInSeconds_{10 * 60.0s};
#if qCompilerAndStdLib_template_template_argument_as_different_template_paramters_Buggy
    static Memoizer<optional<tuple<GEOLocationInformation, InternetServiceProvider>>, CACHE_BWA_, InternetAddress> sMemoizeCache_ = {
#else
    static Memoizer<optional<tuple<GEOLocationInformation, InternetServiceProvider>>, Cache::SynchronizedTimedCache, InternetAddress> sMemoizeCache_ = {
#endif
        [] (InternetAddress ia) -> optional<tuple<GEOLocationInformation, InternetServiceProvider>> {
            using namespace DataExchange;
            using namespace IO::Network::Transfer;
            Debug::TraceContextBumper ctx{"GEOLocAndISPLookup::{}... real lookup - cache miss"};

            constexpr Time::DurationSeconds kTimeout_{5s};
            auto&&                          connection = Connection::New ();
            connection.SetTimeout (kTimeout_);
            Mapping<String, VariantValue> m = Variant::JSON::Reader ()
                                                  .Read (connection.GET (URI{"http://ip-api.com/json/" + ia.ToString ()}).GetDataTextInputStream ())
                                                  .As<Mapping<String, VariantValue>> ();
            GEOLocationInformation geoloc{};
            auto                   cvt = [] (optional<VariantValue> v) -> optional<String> {
                return v ? optional<String>{v->As<String> ()} : optional<String>{};
            };
            geoloc.fRegionCode         = cvt (m.Lookup ("region"_k));
            geoloc.fCountryCode        = cvt (m.Lookup ("countryCode"_k));
            geoloc.fCity               = cvt (m.Lookup ("city"_k));
            geoloc.fPostalCode         = cvt (m.Lookup ("zip"_k));
            optional<VariantValue> lat = m.Lookup ("lat"_k);
            optional<VariantValue> lon = m.Lookup ("lon"_k);
            if (lat and lon) {
                geoloc.fLatitudeAndLongitude = make_tuple (lat->As<float> (), lon->As<float> ());
            }
            InternetServiceProvider isp{};
            isp.name = NormalizeISPName_ (cvt (m.Lookup ("isp"_k)));
            return make_tuple (geoloc, isp);
        },
        Cache::SynchronizedTimedCache<tuple<InternetAddress>, optional<tuple<GEOLocationInformation, InternetServiceProvider>>>{kInfoTimeoutInSeconds_}
    };
    return sMemoizeCache_ (ia);
}
