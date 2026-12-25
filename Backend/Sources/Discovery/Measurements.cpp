/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <algorithm>
#include <cmath>
#include <concepts>
#include <mutex>
#include <numeric>
#include <random>
#include <vector>

#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Mapping.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Execution/Finally.h"
#include "Stroika/Foundation/Execution/Logger.h"
#include "Stroika/Foundation/Execution/Sleep.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/Execution/WaitableEvent.h"
#include "Stroika/Foundation/IO/Network/DNS.h"
#include "Stroika/Foundation/IO/Network/InternetProtocol/ICMP.h"
#include "Stroika/Foundation/Time/Realtime.h"

#include "Stroika/Frameworks/NetworkMonitor/Ping.h"
#include "Stroika/Frameworks/SystemPerformance/Instruments/Network.h"

#include "NetworkInterfaces.h"
#include "Networks.h"

#include "Measurements.h"

using namespace std;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::IO::Network;

using Execution::Logger;
using Execution::Synchronized;

namespace Thread = Execution::Thread;

using namespace WhyTheFuckIsMyNetworkSoSlow;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::Discovery;

namespace Ping              = Stroika::Frameworks::NetworkMonitor::Ping;
namespace NetworkInstrument = Stroika::Frameworks::SystemPerformance::Instruments::Network;

/*
 ********************************************************************************
 ************************* Discovery::MeasurementSeries **************************
 ********************************************************************************
 */
bool MeasurementSeries::IsProbed () const
{
    return fKind == Kind::eGateway or fKind == Kind::eGatewayByLink or fKind == Kind::eISP or fKind == Kind::eInternet or fKind == Kind::eDevice;
}

bool MeasurementSeries::IsDNS () const
{
    return fKind == Kind::eDNS or fKind == Kind::eDNSPopular;
}

String MeasurementSeries::GetCanonicalText () const
{
    // a set's members as text, sorted
    auto members = [] (const auto& set) {
        vector<String> texts;
        for (const auto& m : set) {
            if constexpr (same_as<remove_cvref_t<decltype (m)>, String>) {
                texts.push_back (m);
            }
            else {
                texts.push_back (m.template As<String> ());
            }
        }
        ranges::sort (texts);
        StringBuilder sb;
        for (const String& t : texts) {
            if (not sb.empty ()) {
                sb << ","sv;
            }
            sb << t;
        }
        return sb.str ();
    };
    StringBuilder sb;
    sb << "kind="sv << Characters::ToString (fKind);
    sb << ";interfaces="sv << members (fInterfaces);
    sb << ";networkAddresses="sv << members (fNetworkAddresses);
    sb << ";gateways="sv << members (fGateways);
    sb << ";gatewayHardwareAddresses="sv << members (fGatewayHardwareAddresses);
    // each only when present, so a probed series' text - and so its ID - is what it was before they were added
    if (fTarget) {
        sb << ";target="sv << fTarget->As<String> ();
    }
    if (fTargetHardwareAddress) {
        sb << ";targetHardwareAddress="sv << *fTargetHardwareAddress;
    }
    if (fSSID) {
        sb << ";ssid="sv << *fSSID;
    }
    return sb;
}

String MeasurementSeries::ToString () const
{
    return "{"sv + GetCanonicalText () + "}"sv;
}

/*
 ********************************************************************************
 ************************ Discovery::MeasurementInterval *************************
 ********************************************************************************
 */
String MeasurementInterval::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "Start: "sv << fStart;
    sb << ", Length: "sv << fLength.count () << "s"sv;
    sb << ", Tried: "sv << fTried;
    sb << ", Answered: "sv << fAnswered;
    sb << ", Min: "sv << fMin;
    sb << ", Average: "sv << fAverage;
    sb << ", Max: "sv << fMax;
    sb << ", P95: "sv << fP95;
    sb << ", Jitter: "sv << fJitter;
    sb << "}"sv;
    return sb;
}

/*
 ********************************************************************************
 ************************** Discovery::MeasurementsMgr ***************************
 ********************************************************************************
 */
namespace {
    // the probes that find the path out - the network holding the default route (TTL 1), the ISP's first router (a TTL
    // above that) - go toward a public host
    constexpr InternetAddress       kPathProbeTarget_{1, 1, 1, 1};
    constexpr Time::DurationSeconds kPathProbeTimeout_{2s};
    // the TTLs tried for the ISP's first router: past the gateway, and past a second router in the house (an ISP's own)
    constexpr unsigned int kMaxISPHopTTL_{8};
    // how often to look for the ISP's first router again, when none was found
    constexpr Time::DurationSeconds kISPHopRetry_{1h};

    // The public hosts to choose from (fAutomaticPublicHosts), the preferred first: public DNS servers, each run by someone
    // else, and each at many places in the world under its one address. All of the first three are blocked in some countries;
    // the last three are near in China and Russia.
    constexpr InternetAddress kWellKnownHosts_[]{
        InternetAddress{1, 1, 1, 1},        // Cloudflare
        InternetAddress{8, 8, 8, 8},        // Google
        InternetAddress{9, 9, 9, 9},        // Quad9
        InternetAddress{208, 67, 222, 222}, // OpenDNS (Cisco)
        InternetAddress{94, 140, 14, 14},   // AdGuard
        InternetAddress{76, 76, 2, 0},      // Control D
        InternetAddress{95, 85, 95, 85},    // Gcore
        InternetAddress{223, 5, 5, 5},      // Alibaba
        InternetAddress{119, 29, 29, 29},   // DNSPod (Tencent)
        InternetAddress{77, 88, 8, 8},      // Yandex
    };
    constexpr size_t kPublicHostsWanted_{3};
    // ms: a host further away than this is taken only if too few are nearer: what slows the way to it is seldom the user's line
    constexpr double kFarHost_{150};
    // how often to choose again - sooner while too few answer
    constexpr Time::DurationSeconds kChooseHostsEvery_{24h};
    constexpr Time::DurationSeconds kChooseHostsRetry_{1h};

    // A burst's DNS lookups: one of each name, fProbeSpacing apart (each is sent to others' servers, so not as many as the
    // probes). A trailing dot marks a name as complete, so the resolver does not also try it in the search domains.
    //
    // Any name made up in these domains has an address - whoever has a site there gets a name - so the answer to one shows
    // that DNS works, and no cache can give it. (A made-up name that does not exist would not do: the OS gives the same
    // answer when it cannot reach a DNS server.)
    constexpr string_view kDNSMadeUpNameDomains_[]{"github.io."sv, "blogspot.com."sv, "wordpress.com."sv, "netlify.app."sv, "myshopify.com."sv};
    constexpr string_view kDNSPopularNames_[]{"www.google.com."sv, "www.microsoft.com."sv, "www.amazon.com."sv, "www.apple.com."sv, "www.cloudflare.com."sv};
    // over 5 seconds, which many resolvers wait for one DNS server before asking the next: so that lookup counts as slow, not lost
    constexpr Time::DurationSeconds kDNSTimeout_{8s};

    Synchronized<MeasurementOptions>                                     sOptions_;
    Synchronized<function<Set<InternetAddress> ()>>                      sWatchedDeviceAddresses_; // SetWatchedDeviceAddresses
    unique_ptr<Execution::WaitableEvent>                                 sOptionsChanged_;         // while the Activator exists
    Synchronized<Sequence<pair<MeasurementSeries, MeasurementInterval>>> sFinished_;
    Synchronized<Mapping<String, pair<MeasurementSeries, Sequence<MeasurementSample>>>> sRecent_; // by series' canonical text
    Thread::Ptr                                                                         sProbesThread_;
    Thread::Ptr                                                                         sSamplesThread_;

    // What a burst probes: its series' target - or, with fTTL, toward fPingTarget with that TTL, answered by the series'
    // target's TTL-expired reply (as traceroute times a hop). A DNS series has no target: its burst is lookups.
    struct Probe_ {
        MeasurementSeries        fSeries;
        InternetAddress          fPingTarget{};
        optional<unsigned int>   fTTL;
        optional<InterfaceIndex> fInterfaceIndex{}; // the interface to probe through - none: the one the OS picks
    };

    // The ISP's first router, as last looked for, and for which network
    struct ISPHop_ {
        Set<InternetAddress>      fGateways;
        Set<String>               fGatewayHardwareAddresses;
        optional<InternetAddress> fRouter;
        unsigned int              fTTL{};
        Time::TimePointSeconds    fFoundAt{};
        bool                      fUnanswered{}; // its last burst got no answer: look again
    };

    // The public hosts, as last chosen, and for which network
    struct ChosenHosts_ {
        Set<InternetAddress>      fGateways;
        Set<String>               fGatewayHardwareAddresses;
        Sequence<InternetAddress> fHosts;
        Time::TimePointSeconds    fChooseAgainAt{};
    };

    /*
     *  Keeps samples of series for GetRecentSamples, and drops what has grown older than kRecentSamplesKept - a series'
     *  whole, once its last sample has (a device no longer watched, say). A series' samples come in time order.
     */
    void KeepRecent_ (const MeasurementSeries& series, const Sequence<MeasurementSample>& samples)
    {
        DateTime oldest = DateTime::NowUTC () - MeasurementsMgr::kRecentSamplesKept;
        String   key    = series.GetCanonicalText ();
        auto     recent = sRecent_.rwget ();
        auto     kept   = recent->LookupValue (key, make_pair (series, Sequence<MeasurementSample>{}));
        kept.second += samples;
        size_t older = 0;
        while (older < kept.second.size () and kept.second[older].fAt < oldest) {
            ++older;
        }
        if (older != 0) {
            kept.second = Sequence<MeasurementSample>{kept.second.Skip (older)};
        }
        recent->Add (key, kept);
        recent->RemoveAll ([&] (const Stroika::Foundation::Common::KeyValuePair<String, pair<MeasurementSeries, Sequence<MeasurementSample>>>& kv) {
            return kv.fValue.second.empty () or kv.fValue.second.Last ()->fAt < oldest;
        });
    }

    Sequence<optional<double>> Values_ (const Sequence<MeasurementSample>& samples)
    {
        return samples.Map<Sequence<optional<double>>> ([] (const MeasurementSample& s) { return s.fValue; });
    }

    /*
     *  A burst of probes: each sent when, and its round-trip time in milliseconds (none if not answered) - or nullopt if
     *  this process cannot probe at all: on Linux without root, where net.ipv4.ping_group_range leaves out its group
     *  (@see Ping::Pinger).
     */
    optional<Sequence<MeasurementSample>> Burst_ (const Probe_& probe, const MeasurementOptions& options)
    {
        optional<Ping::Pinger> pinger;
        try {
            pinger.emplace (probe.fPingTarget, Ping::Options{.fTimeout = options.fProbeTimeout, .fInterfaceIndex = probe.fInterfaceIndex});
        }
        catch (const Thread::AbortException&) {
            Execution::ReThrow ();
        }
        catch (...) {
            if (probe.fInterfaceIndex) {
                // that interface may be gone since it was listed; if no probe can be sent at all, the others say so
                DbgTrace ("Measurements: cannot probe through interface {}: {}"_f, probe.fSeries.fInterfaces, current_exception ());
                return nullopt;
            }
            static once_flag sWarned_;
            call_once (sWarned_, [] () {
                Logger::sThe.Log (Logger::eWarning, "Measurements: cannot probe ({}) - on Linux that needs root, or net.ipv4.ping_group_range to include WTF's group"_f,
                                  current_exception ());
            });
            return nullopt;
        }
        Sequence<MeasurementSample> result;
        for (unsigned int i = 0; i < options.fProbesPerBurst; ++i) {
            Time::TimePointSeconds start = Time::GetTickCount ();
            DateTime               sent  = DateTime::NowUTC ();
            // timed here: Ping's own time comes from a timestamp in whole milliseconds
            auto             elapsedMS = [&] () -> double { return (Time::GetTickCount () - start).count () * 1000; };
            optional<double> rtt; // none: not answered
            try {
                if (probe.fTTL) {
                    try {
                        (void)pinger->RunOnce (*probe.fTTL); // reached the target itself: the path got shorter
                    }
                    catch (const InternetProtocol::ICMP::TTLExpiredException& e) {
                        // from another router, the path changed: not this series' answer
                        if (e.GetUnreachedIP () == probe.fSeries.fTarget) {
                            rtt = elapsedMS ();
                        }
                    }
                }
                else {
                    (void)pinger->RunOnce ();
                    rtt = elapsedMS ();
                }
            }
            catch (const Thread::AbortException&) {
                Execution::ReThrow ();
            }
            catch (...) {
                // timed out, unreachable, ...
            }
            result += MeasurementSample{.fAt = sent, .fValue = rtt};
            Execution::SleepUntil (start + options.fProbeSpacing);
        }
        return result;
    }

    // a name in domain nobody has looked up before
    String MakeUpName_ (string_view domain)
    {
        random_device rd;
        return "wtf-{:08x}{:08x}.{}"_f(static_cast<uint32_t> (rd ()), static_cast<uint32_t> (rd ()), String{domain});
    }

    /*
     *  A burst of DNS lookups, one after another: each started when, and how long it took in milliseconds (none if it failed,
     *  or got no answer within kDNSTimeout_). madeUpNames: of names made up in kDNSMadeUpNameDomains_; else of kDNSPopularNames_.
     */
    Sequence<MeasurementSample> DNSBurst_ (const DNS::Ptr& resolver, bool madeUpNames, const MeasurementOptions& options)
    {
        span<const string_view> names = madeUpNames ? span<const string_view>{kDNSMadeUpNameDomains_} : span<const string_view>{kDNSPopularNames_};
        auto name = [&] (size_t i) { return madeUpNames ? MakeUpName_ (names[i % names.size ()]) : String{names[i % names.size ()]}; };
        Sequence<MeasurementSample> result;
        for (size_t i = 0; i < names.size (); ++i) {
            DateTime               sent       = DateTime::NowUTC ();
            Time::TimePointSeconds burstStart = Time::GetTickCount ();
            optional<double>       took; // none: not answered
            // twice, with another name, before it counts as lost: one domain may go away, or stop answering for such names
            for (size_t n : {i, i + 1}) {
                Time::TimePointSeconds start  = Time::GetTickCount ();
                auto                   answer = resolver.GetHostAddressesQuietly (name (n));
                if (answer) {
                    took = (Time::GetTickCount () - start).count () * 1000;
                    break;
                }
                if (answer.error ().code () == errc::timed_out) {
                    break; // DNS itself, not that name
                }
            }
            result += MeasurementSample{.fAt = sent, .fValue = took};
            Execution::SleepUntil (burstStart + options.fProbeSpacing);
        }
        return result;
    }

    double RoundToThousandths_ (double v)
    {
        return round (v * 1000) / 1000;
    }

    // jitter is for round-trip times only: the average change between successive answers
    MeasurementInterval Summarize_ (const DateTime& start, chrono::seconds length, const Sequence<optional<double>>& values, bool withJitter)
    {
        MeasurementInterval result{.fStart = start, .fLength = length, .fTried = static_cast<unsigned int> (values.size ())};
        vector<double>      answered;
        for (const optional<double>& v : values) {
            if (v) {
                answered.push_back (*v);
            }
        }
        result.fAnswered = static_cast<unsigned int> (answered.size ());
        if (not answered.empty ()) {
            ranges::sort (answered);
            result.fMin     = RoundToThousandths_ (answered.front ());
            result.fMax     = RoundToThousandths_ (answered.back ());
            result.fAverage = RoundToThousandths_ (accumulate (answered.begin (), answered.end (), 0.0) / answered.size ());
            // nearest rank: the smallest at or above which 95% of the answers are
            result.fP95 = RoundToThousandths_ (answered[static_cast<size_t> (ceil (0.95 * answered.size ())) - 1]);
        }
        if (withJitter) {
            // successive probes both answered
            double           changes{};
            unsigned int     nChanges{};
            optional<double> previous;
            for (const optional<double>& v : values) {
                if (v and previous) {
                    changes += abs (*v - *previous);
                    ++nChanges;
                }
                previous = v;
            }
            if (nChanges != 0) {
                result.fJitter = RoundToThousandths_ (changes / nChanges);
            }
        }
        return result;
    }

    /*
     *  The network holding the default route: the one whose gateway answers a probe toward a public host sent with a TTL
     *  of 1, as traceroute finds its first hop. If none answers so, the one network with a gateway, if there is just one.
     */
    optional<Network> DefaultRouteNetwork_ (const Sequence<Network>& networks)
    {
        try {
            (void)Ping::Pinger{kPathProbeTarget_, Ping::Options{.fTimeout = kPathProbeTimeout_}}.RunOnce (1);
        }
        catch (const Thread::AbortException&) {
            Execution::ReThrow ();
        }
        catch (const InternetProtocol::ICMP::TTLExpiredException& e) {
            if (optional<Network> n = networks.First ([&] (const Network& n) { return n.fGateways.Contains (e.GetUnreachedIP ()); })) {
                return n;
            }
        }
        catch (...) {
            // cannot probe, or no answer
        }
        Sequence<Network> withGateways{networks.Where ([] (const Network& n) { return not n.fGateways.empty (); })};
        if (withGateways.size () == 1) {
            return withGateways[0];
        }
        return nullopt;
    }

    /*
     *  The ISP's first router: the first hop past the gateway, toward a public host, with a public address - so not a
     *  second router in the house, as an ISP's own often is (192.168.1.1 behind the user's router, say) - found as
     *  traceroute finds hops. A hop that does not answer is passed over. Its address and TTL, or nullopt if no hop
     *  within kMaxISPHopTTL_ answers so, or if this process cannot probe (@see Burst_, which warns of that).
     */
    optional<pair<InternetAddress, unsigned int>> FindISPRouter_ ()
    {
        optional<Ping::Pinger> pinger;
        try {
            pinger.emplace (kPathProbeTarget_, Ping::Options{.fTimeout = kPathProbeTimeout_});
        }
        catch (const Thread::AbortException&) {
            Execution::ReThrow ();
        }
        catch (...) {
            DbgTrace ("Measurements: cannot look for the ISP's router: {}"_f, current_exception ());
            return nullopt;
        }
        for (unsigned int ttl = 2; ttl <= kMaxISPHopTTL_; ++ttl) {
            try {
                (void)pinger->RunOnce (ttl);
                return nullopt; // reached the target, with no public router before it
            }
            catch (const Thread::AbortException&) {
                Execution::ReThrow ();
            }
            catch (const InternetProtocol::ICMP::TTLExpiredException& e) {
                InternetAddress a = e.GetUnreachedIP ();
                if (not a.IsPrivateAddress () and not a.IsLinkLocalAddress () and not a.IsLocalhostAddress ()) {
                    return make_pair (a, ttl);
                }
            }
            catch (const InternetProtocol::ICMP::DestinationUnreachableException&) {
                return nullopt;
            }
            catch (...) {
                // no answer from this hop: try the next
            }
        }
        return nullopt;
    }

    /*
     *  The ISP's first router for network n - looked for again when the network changes, when its last burst got no
     *  answer, and (if none was found) every kISPHopRetry_
     */
    optional<pair<InternetAddress, unsigned int>> ISPRouter_ (const Network& n, optional<ISPHop_>* cache)
    {
        RequireNotNull (cache);
        Time::TimePointSeconds now = Time::GetTickCount ();
        if (not *cache or (*cache)->fGateways != n.fGateways or (*cache)->fGatewayHardwareAddresses != n.fGatewayHardwareAddresses or
            (*cache)->fUnanswered or (not(*cache)->fRouter and now - (*cache)->fFoundAt > kISPHopRetry_)) {
            optional<pair<InternetAddress, unsigned int>> found = FindISPRouter_ ();
            DbgTrace ("Measurements: the ISP's first router: {}"_f, found ? "{} (TTL {})"_f(found->first, found->second) : "none found"_k);
            *cache = ISPHop_{.fGateways                 = n.fGateways,
                             .fGatewayHardwareAddresses = n.fGatewayHardwareAddresses,
                             .fRouter                   = found ? optional<InternetAddress>{found->first} : nullopt,
                             .fTTL                      = found ? found->second : 0,
                             .fFoundAt                  = now};
        }
        if ((*cache)->fRouter) {
            return make_pair (*(*cache)->fRouter, (*cache)->fTTL);
        }
        return nullopt;
    }

    /*
     *  Ping each of hosts a few times, and keep the fastest answer of each, ms, in fastest - which may hold one from before.
     *  The fastest, as bad Wi-Fi delays some of them.
     */
    void PingHosts_ (span<const InternetAddress> hosts, span<optional<double>> fastest)
    {
        Require (fastest.size () >= hosts.size ());
        const MeasurementOptions kOptions{.fProbesPerBurst = 5, .fProbeSpacing = 200ms, .fProbeTimeout = 1s};
        Sequence<Thread::Ptr>    threads;
        [[maybe_unused]] auto&&  cleanup = Execution::Finally ([&] () noexcept {
            Thread::SuppressInterruptionInContext suppressInterruption; // must wait for them to finish
            Thread::AbortAndWaitForDone (threads);
        });
        for (size_t i = 0; i < hosts.size (); ++i) {
            threads += Thread::New (
                [&kOptions, &best = fastest[i], host = hosts[i]] () {
                    if (optional<Sequence<MeasurementSample>> samples = Burst_ (Probe_{.fPingTarget = host}, kOptions)) {
                        for (const MeasurementSample& s : *samples) {
                            if (s.fValue) {
                                best = min (best.value_or (*s.fValue), *s.fValue);
                            }
                        }
                    }
                },
                Thread::eAutoStart, "Try public host"sv);
        }
        for (const Thread::Ptr& t : threads) {
            t.Join ();
        }
    }

    /*
     *  The first kPublicHostsWanted_ of kWellKnownHosts_ that answer from here and are not far away; if there are too few of
     *  those, far ones too - so fewer than that only if no more answer.
     *
     *  In the list's order, not the nearest first: which are nearest changes from one time to the next, and a host's usual
     *  round trip is known only for one kept. Where the first ones do, the others are never contacted.
     */
    Sequence<InternetAddress> ChooseHosts_ ()
    {
        constexpr span<const InternetAddress> kAll{kWellKnownHosts_};
        vector<optional<double>>              fastest (kAll.size ());
        auto                                  answering = [&] (bool farAway) {
            Sequence<InternetAddress> result;
            for (size_t i = 0; i < kAll.size (); ++i) {
                if (fastest[i] and (*fastest[i] > kFarHost_) == farAway) {
                    result += kAll[i];
                }
            }
            return result;
        };
        PingHosts_ (kAll.first (kPublicHostsWanted_), fastest);
        if (answering (false).size () < kPublicHostsWanted_) {
            // the first ones again too: bad Wi-Fi can lose everything for a second or two
            PingHosts_ (kAll, fastest);
        }
        return Sequence<InternetAddress>{(answering (false) + answering (true)).Take (kPublicHostsWanted_)};
    }

    /*
     *  The public hosts chosen to probe through network n - again when the network changes, and every kChooseHostsEvery_: one
     *  that no longer answers is replaced within a day.
     */
    Sequence<InternetAddress> AutomaticPublicHosts_ (const Network& n, optional<ChosenHosts_>* cache)
    {
        RequireNotNull (cache);
        Time::TimePointSeconds now = Time::GetTickCount ();
        bool sameNetwork = *cache and (*cache)->fGateways == n.fGateways and (*cache)->fGatewayHardwareAddresses == n.fGatewayHardwareAddresses;
        if (not sameNetwork or now >= (*cache)->fChooseAgainAt) {
            Sequence<InternetAddress> hosts     = ChooseHosts_ ();
            Time::DurationSeconds     chosenFor = hosts.size () == kPublicHostsWanted_ ? kChooseHostsEvery_ : kChooseHostsRetry_;
            if (hosts.empty ()) {
                // the internet is down, more likely than all of them blocked: go on probing, and choose at the next burst
                hosts     = sameNetwork ? (*cache)->fHosts : Sequence<InternetAddress>{span{kWellKnownHosts_}.first (kPublicHostsWanted_)};
                chosenFor = 0s;
            }
            DbgTrace ("Measurements: public hosts: {}"_f, hosts);
            *cache = ChosenHosts_{
                .fGateways = n.fGateways, .fGatewayHardwareAddresses = n.fGatewayHardwareAddresses, .fHosts = hosts, .fChooseAgainAt = now + chosenFor};
        }
        return (*cache)->fHosts;
    }

    // a network's label, for a series measured on it
    MeasurementSeries Label_ (MeasurementSeries::Kind kind, const Network& n, const Set<String>& interfaces)
    {
        return MeasurementSeries{.fKind                     = kind,
                                 .fInterfaces               = interfaces,
                                 .fNetworkAddresses         = n.fNetworkAddresses,
                                 .fGateways                 = n.fGateways,
                                 .fGatewayHardwareAddresses = n.fGatewayHardwareAddresses};
    }

    // the addresses of the devices the user watches, now - none if none are, or if they cannot be had now
    Set<InternetAddress> WatchedDeviceAddresses_ ()
    {
        try {
            auto addresses = sWatchedDeviceAddresses_.cget (); // held through the call: SetWatchedDeviceAddresses waits for it
            if (addresses.cref ()) {
                return addresses.cref () ();
            }
        }
        catch (const Thread::AbortException&) {
            Execution::ReThrow ();
        }
        catch (...) {
            DbgTrace ("Measurements: no watched devices this time: {}"_f, current_exception ());
        }
        return Set<InternetAddress>{};
    }

    /*
     *  What to probe now: each network's gateways (over each link to one, too, where there are several), the devices
     *  the user watches, and through the network holding the default route the ISP's first router, the public hosts,
     *  and DNS lookups - as options say, and over IPv4 only, as Stroika's Ping is (v3.0d25).
     */
    Sequence<Probe_> CurrentProbes_ (const MeasurementOptions& options, optional<ISPHop_>* ispHop, optional<ChosenHosts_>* chosenHosts)
    {
        Sequence<Network>            networks   = NetworksMgr::sThe.CollectActiveNetworks ();
        Collection<NetworkInterface> interfaces = NetworkInterfacesMgr::sThe.CollectAllNetworkInterfaces ();
        auto                         label = [&] (MeasurementSeries::Kind kind, const Network& n, const optional<InternetAddress>& target) {
            Set<String> networkInterfaces;
            for (const NetworkInterface& i : interfaces) {
                if (n.fAttachedNetworkInterfaces.Contains (i.fGUID)) {
                    networkInterfaces += i.fInterfaceID;
                }
            }
            MeasurementSeries result = Label_ (kind, n, networkInterfaces);
            result.fTarget           = target;
            return result;
        };
        Sequence<Probe_> result;
        if (options.fGateways) {
            for (const Network& n : networks) {
                for (const InternetAddress& g : n.fGateways) {
                    if (g.GetAddressFamily () == InternetAddress::AddressFamily::V4) {
                        result += Probe_{.fSeries = label (MeasurementSeries::Kind::eGateway, n, g), .fPingTarget = g};
                        // That goes by the link the OS prefers (wired over Wi-Fi). With several links to the gateway, each is
                        // probed on its own as well, so they can be compared
                        Sequence<NetworkInterface> links{interfaces.Where ([&] (const NetworkInterface& i) {
                            return n.fAttachedNetworkInterfaces.Contains (i.fGUID) and i.fIndex and i.fStatus and
                                   i.fStatus->Contains (NetworkInterface::Status::eRunning) and
                                   i.fBindings.fAddressRanges.Any ([&] (const CIDR& c) { return c.GetRange ().Contains (g); });
                        })};
                        if (links.size () > 1) {
                            for (const NetworkInterface& i : links) {
                                Probe_ p{.fSeries = label (MeasurementSeries::Kind::eGatewayByLink, n, g), .fPingTarget = g, .fInterfaceIndex = i.fIndex};
                                p.fSeries.fInterfaces = Set<String>{i.fInterfaceID};
                                result += p;
                            }
                        }
                    }
                }
            }
        }
        if (options.fWatchedDevices) {
            for (const InternetAddress& a : WatchedDeviceAddresses_ ()) {
                // a gateway's address is probed as the gateway already (and so its device has that series)
                if (a.GetAddressFamily () != InternetAddress::AddressFamily::V4 or
                    (options.fGateways and networks.Any ([&] (const Network& n) { return n.fGateways.Contains (a); }))) {
                    continue;
                }
                // labeled by the active network it is in - and not probed while it is in none
                if (optional<Network> n = networks.First ([&] (const Network& n) {
                        return n.fNetworkAddresses.Any ([&] (const CIDR& c) { return c.GetRange ().Contains (a); });
                    })) {
                    result += Probe_{.fSeries = label (MeasurementSeries::Kind::eDevice, *n, a), .fPingTarget = a};
                }
            }
        }
        if (options.fISP or options.fDNS or options.fInternet) {
            if (optional<Network> n = DefaultRouteNetwork_ (networks)) {
                if (options.fISP) {
                    if (optional<pair<InternetAddress, unsigned int>> router = ISPRouter_ (*n, ispHop)) {
                        result += Probe_{.fSeries     = label (MeasurementSeries::Kind::eISP, *n, router->first),
                                         .fPingTarget = kPathProbeTarget_,
                                         .fTTL        = router->second};
                    }
                }
                if (options.fInternet) {
                    Sequence<InternetAddress> hosts =
                        options.fAutomaticPublicHosts ? AutomaticPublicHosts_ (*n, chosenHosts) : Sequence<InternetAddress>{};
                    for (const InternetAddress& h : (hosts + options.fPublicHosts).Distinct ()) {
                        result += Probe_{.fSeries = label (MeasurementSeries::Kind::eInternet, *n, h), .fPingTarget = h};
                    }
                }
                if (options.fDNS) {
                    for (MeasurementSeries::Kind kind : {MeasurementSeries::Kind::eDNS, MeasurementSeries::Kind::eDNSPopular}) {
                        result += Probe_{.fSeries = label (kind, *n, nullopt)};
                    }
                }
            }
        }
        return result;
    }

    // the start of the interval holding t: a multiple of interval since the UNIX epoch, so on UTC boundaries
    DateTime IntervalStart_ (const DateTime& t, chrono::seconds interval)
    {
        time_t i = interval.count ();
        return DateTime{t.As<time_t> () / i * i};
    }

    // the next interval's start
    DateTime NextIntervalStart_ (const DateTime& t, chrono::seconds interval)
    {
        time_t i = interval.count ();
        return DateTime{(t.As<time_t> () / i + 1) * i};
    }

    void ProbesLoop_ ()
    {
        Debug::TraceContextBumper ctx{"Discovery::ProbesLoop_"};
        optional<ISPHop_>         ispHop;
        optional<ChosenHosts_>    chosenHosts;
        // its own, not DNS::sThe: the lookups of devices' names use that one's few threads, and these would wait for them. More
        // threads than bursts, as a lookup given up holds its thread until the OS gives up too.
        const DNS::Ptr dnsResolver = DNS::NativePlatform::New ({{.fTimeout = kDNSTimeout_}, 4});
        while (true) {
            try {
                MeasurementOptions options = sOptions_.load ();
                DateTime           start   = NextIntervalStart_ (DateTime::NowUTC (), options.fInterval);
                if (Time::Duration wait = start - DateTime::NowUTC (); wait > 0s) {
                    if (sOptionsChanged_->WaitQuietly (wait) == Execution::WaitableEvent::WaitStatus::eTriggered) {
                        sOptionsChanged_->Reset ();
                        continue; // new options: the next interval may start sooner
                    }
                }
                Sequence<Probe_> probes = CurrentProbes_ (options, &ispHop, &chosenHosts);
                // the bursts at once, so an interval's probes all come from the same moment
                Synchronized<Sequence<pair<MeasurementSeries, MeasurementInterval>>> finished;
                Sequence<Thread::Ptr>                                                bursts;
                [[maybe_unused]] auto&&                                              cleanup = Execution::Finally ([&] () noexcept {
                    Thread::SuppressInterruptionInContext suppressInterruption; // must wait for them to finish
                    Thread::AbortAndWaitForDone (bursts);
                });
                for (const Probe_& p : probes) {
                    bursts += Thread::New (
                        [&finished, &options, &dnsResolver, p, start] () {
                            if (p.fSeries.IsDNS ()) {
                                Sequence<MeasurementSample> samples =
                                    DNSBurst_ (dnsResolver, p.fSeries.fKind == MeasurementSeries::Kind::eDNS, options);
                                // no jitter: each lookup is of another name
                                finished.rwget ()->Append (make_pair (p.fSeries, Summarize_ (start, options.fInterval, Values_ (samples), false)));
                                KeepRecent_ (p.fSeries, samples);
                            }
                            else if (optional<Sequence<MeasurementSample>> samples = Burst_ (p, options)) {
                                finished.rwget ()->Append (make_pair (p.fSeries, Summarize_ (start, options.fInterval, Values_ (*samples), true)));
                                KeepRecent_ (p.fSeries, *samples);
                            }
                        },
                        Thread::eAutoStart, "Measurement burst"sv);
                }
                for (const Thread::Ptr& t : bursts) {
                    t.Join ();
                }
                if (ispHop) {
                    ispHop->fUnanswered = finished.cget ()->Any (
                        [] (const auto& f) { return f.first.fKind == MeasurementSeries::Kind::eISP and f.second.fAnswered == 0; });
                }
                DbgTrace ("Measurements: {} of {} series probed, for the interval starting {}"_f, finished.cget ()->size (), probes.size (), start);
                sFinished_.rwget ()->AppendAll (finished.load ());
            }
            catch (const Thread::AbortException&) {
                Execution::ReThrow ();
            }
            catch (...) {
                Logger::sThe.Log (Logger::eWarning, "Measurements: ignoring exception (will retry at the next interval): {}"_f, current_exception ());
            }
        }
    }

    /*
     *  Wi-Fi and traffic, read from the OS every fSampleInterval: one sample of each series (a rate since the last read,
     *  for a counter), each interval's samples summarized as one interval when the next begins.
     */
    class Sampler_ {
    public:
        void Sample (const MeasurementOptions& options)
        {
            DateTime now           = DateTime::NowUTC ();
            DateTime intervalStart = IntervalStart_ (now, options.fInterval);
            fReadAt_               = now;
            if (fIntervalStart != intervalStart or fIntervalLength != options.fInterval) {
                Finish ();
                fIntervalStart  = intervalStart;
                fIntervalLength = options.fInterval;
            }
            NetworkInstrument::Info      info       = fInstrument_.CaptureOneMeasurement<NetworkInstrument::Info> ();
            Time::TimePointSeconds       at         = Time::GetTickCount ();
            Sequence<Network>            networks   = NetworksMgr::sThe.CollectActiveNetworks ();
            Collection<NetworkInterface> interfaces = NetworkInterfacesMgr::sThe.CollectAllNetworkInterfaces ();
            for (const NetworkInstrument::InterfaceInfo& ii : info.fInterfaces.value_or (Collection<NetworkInstrument::InterfaceInfo>{})) {
                const IO::Network::Interface& i = ii.fInterface;
                // only an interface on a network: so not loopback, nor one with no address (a container's end of a veth pair)
                optional<NetworkInterface> wtfInterface =
                    interfaces.First ([&] (const NetworkInterface& wi) { return wi.fInterfaceID == i.fInterfaceID; });
                if (not wtfInterface) {
                    continue;
                }
                Sequence<Network> on =
                    networks.Where ([&] (const Network& n) { return n.fAttachedNetworkInterfaces.Contains (wtfInterface->fGUID); });
                if (on.empty ()) {
                    continue;
                }
                // its networks as one label: an interface is on one network for IPv4 and another for IPv6, say
                Network network;
                for (const Network& n : on) {
                    network.fNetworkAddresses += n.fNetworkAddresses;
                    network.fGateways += n.fGateways;
                    network.fGatewayHardwareAddresses += n.fGatewayHardwareAddresses;
                }
                auto label = [&] (MeasurementSeries::Kind kind) { return Label_ (kind, network, Set<String>{i.fInterfaceID}); };
                if (options.fWiFi and i.fWirelessInfo and i.fWirelessInfo->fState == IO::Network::Interface::WirelessInfo::State::eConnected) {
                    auto wifiLabel = [&] (MeasurementSeries::Kind kind) {
                        MeasurementSeries s      = label (kind);
                        s.fTargetHardwareAddress = i.fWirelessInfo->fMACAddress;
                        s.fSSID                  = i.fWirelessInfo->fSSID;
                        return s;
                    };
                    Add_ (wifiLabel (MeasurementSeries::Kind::eWiFiSignalQuality), i.fWirelessInfo->fSignalQuality);
                    Add_ (wifiLabel (MeasurementSeries::Kind::eWiFiReceiveRate), Double_ (i.fReceiveLinkSpeedBaud));
                    Add_ (wifiLabel (MeasurementSeries::Kind::eWiFiTransmitRate), Double_ (i.fTransmitSpeedBaud));
                }
                if (options.fTraffic) {
                    const NetworkInstrument::IOStatistics& s = ii.fIOStatistics;
                    // a rate from the OS's counters, else the rate the instrument gives
                    AddRate_ (label (MeasurementSeries::Kind::eBytesReceived), s.fTotalBytesReceived, s.fBytesPerSecondReceived, at);
                    AddRate_ (label (MeasurementSeries::Kind::eBytesSent), s.fTotalBytesSent, s.fBytesPerSecondSent, at);
                    AddRate_ (label (MeasurementSeries::Kind::eErrors), s.fTotalErrors, nullopt, at);
                    AddRate_ (label (MeasurementSeries::Kind::ePacketsDropped), s.fTotalPacketsDropped, nullopt, at);
                }
            }
            // the host's: only the summary has TCP counts
            if (options.fTraffic and info.fSummaryIOStatistics) {
                const NetworkInstrument::IOStatistics& s = *info.fSummaryIOStatistics;
                AddRate_ (MeasurementSeries{.fKind = MeasurementSeries::Kind::eTCPRetransmits}, s.fTotalTCPRetransmittedSegments,
                          s.fTCPRetransmittedSegmentsPerSecond, at);
            }
        }

        // the interval being read, summarized
        void Finish ()
        {
            Sequence<pair<MeasurementSeries, MeasurementInterval>> finished;
            for (const auto& [key, series] : fSamples_) {
                finished += make_pair (series.first, Summarize_ (*fIntervalStart, fIntervalLength, series.second, false));
            }
            if (not finished.empty ()) {
                DbgTrace ("Measurements: {} series read, for the interval starting {}"_f, finished.size (), *fIntervalStart);
            }
            sFinished_.rwget ()->AppendAll (finished);
            fSamples_.clear ();
        }

    private:
        static optional<double> Double_ (const optional<uint64_t>& v)
        {
            return v ? optional<double>{static_cast<double> (*v)} : nullopt;
        }

        // a sample read; one missing still counts as tried
        void Add_ (const MeasurementSeries& series, const optional<double>& value)
        {
            String key = series.GetCanonicalText ();
            auto   s   = fSamples_.LookupValue (key, make_pair (series, Sequence<optional<double>>{}));
            s.second += value;
            fSamples_.Add (key, s);
            KeepRecent_ (series, Sequence<MeasurementSample>{MeasurementSample{.fAt = fReadAt_, .fValue = value}});
        }

        // a counter's rate since its last read - none the first time it is read, and none tried
        void AddRate_ (const MeasurementSeries& series, const optional<uint64_t>& total, const optional<double>& rateGiven, Time::TimePointSeconds at)
        {
            if (total) {
                String key = series.GetCanonicalText ();
                if (optional<pair<uint64_t, Time::TimePointSeconds>> last = fLastTotals_.Lookup (key)) {
                    Time::DurationSeconds elapsed = at - last->second;
                    // a counter that went back was reset (the interface restarted): no rate this time
                    Add_ (series, *total >= last->first and elapsed > 0s ? optional<double>{(*total - last->first) / elapsed.count ()} : nullopt);
                }
                fLastTotals_.Add (key, make_pair (*total, at));
            }
            else if (rateGiven) {
                Add_ (series, rateGiven);
            }
        }

    private:
        NetworkInstrument::Instrument fInstrument_;
        optional<DateTime>            fIntervalStart;           // none until the first sample; fSamples_ is empty while none
        DateTime                      fReadAt_{DateTime::kMin}; // the read in progress's time
        chrono::seconds               fIntervalLength{};
        Mapping<String, pair<MeasurementSeries, Sequence<optional<double>>>> fSamples_;    // by series' canonical text
        Mapping<String, pair<uint64_t, Time::TimePointSeconds>>              fLastTotals_; // by series' canonical text
    };

    void SamplesLoop_ ()
    {
        Debug::TraceContextBumper ctx{"Discovery::SamplesLoop_"};
        Sampler_                  sampler;
        while (true) {
            MeasurementOptions options = sOptions_.load ();
            try {
                if (options.fWiFi or options.fTraffic) {
                    sampler.Sample (options);
                }
                else {
                    sampler.Finish ();
                }
            }
            catch (const Thread::AbortException&) {
                Execution::ReThrow ();
            }
            catch (...) {
                Logger::sThe.Log (Logger::eWarning, "Measurements: ignoring exception reading Wi-Fi and traffic (will retry): {}"_f,
                                  current_exception ());
            }
            Execution::Sleep (options.fSampleInterval);
        }
    }
}

Discovery::MeasurementsMgr::Activator::Activator ()
{
    DbgTrace ("Discovery::MeasurementsMgr::Activator::Activator: starting measurements"_f);
    Require (sProbesThread_ == nullptr);
    sOptionsChanged_ = make_unique<Execution::WaitableEvent> ();
    sProbesThread_   = Thread::New (ProbesLoop_, Thread::eAutoStart, "Measurements"sv);
    sSamplesThread_  = Thread::New (SamplesLoop_, Thread::eAutoStart, "Measurement samples"sv);
}

Discovery::MeasurementsMgr::Activator::~Activator ()
{
    DbgTrace ("Discovery::MeasurementsMgr::Activator::~Activator: stopping measurements"_f);
    Require (sProbesThread_ != nullptr);
    Execution::Thread::SuppressInterruptionInContext suppressInterruption; // must complete this abort and wait for done - this cannot abort/throw
    Thread::AbortAndWaitForDone (Sequence<Thread::Ptr>{sProbesThread_, sSamplesThread_});
    sProbesThread_  = nullptr;
    sSamplesThread_ = nullptr;
    sOptionsChanged_.reset ();
}

MeasurementsMgr MeasurementsMgr::sThe;

auto MeasurementsMgr::TakeFinishedIntervals () -> Sequence<pair<MeasurementSeries, MeasurementInterval>>
{
    Require (sProbesThread_ != nullptr);
    auto                                                   finished = sFinished_.rwget ();
    Sequence<pair<MeasurementSeries, MeasurementInterval>> result   = finished.cref ();
    finished.rwref ().clear ();
    return result;
}

void MeasurementsMgr::SetOptions (const MeasurementOptions& options)
{
    Require (sProbesThread_ != nullptr);
    Require (options.fInterval > 0s and chrono::hours{24} % options.fInterval == 0s);
    Require (options.fProbesPerBurst >= 1);
    Require ((options.fProbesPerBurst - 1) * options.fProbeSpacing + options.fProbeTimeout < options.fInterval);
    Require (options.fSampleInterval > 0s and options.fSampleInterval <= options.fInterval);
    sOptions_.store (options);
    sOptionsChanged_->Set ();
}

MeasurementOptions MeasurementsMgr::GetOptions () const
{
    return sOptions_.load ();
}

void MeasurementsMgr::SetWatchedDeviceAddresses (const function<Set<InternetAddress> ()>& addresses)
{
    sWatchedDeviceAddresses_.store (addresses);
}

auto MeasurementsMgr::GetRecentSamples () const -> Sequence<pair<MeasurementSeries, Sequence<MeasurementSample>>>
{
    DateTime                                                       oldest = DateTime::NowUTC () - kRecentSamplesKept;
    Sequence<pair<MeasurementSeries, Sequence<MeasurementSample>>> result;
    for (const auto& [key, s] : sRecent_.load ()) {
        Sequence<MeasurementSample> newer{s.second.Where ([&] (const MeasurementSample& m) { return m.fAt >= oldest; })};
        if (not newer.empty ()) {
            result += make_pair (s.first, newer);
        }
    }
    return result;
}
