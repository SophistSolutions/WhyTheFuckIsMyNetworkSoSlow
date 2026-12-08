/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <algorithm>
#include <cmath>
#include <concepts>
#include <mutex>
#include <numeric>
#include <vector>

#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Execution/Finally.h"
#include "Stroika/Foundation/Execution/Logger.h"
#include "Stroika/Foundation/Execution/Sleep.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/Execution/WaitableEvent.h"
#include "Stroika/Foundation/IO/Network/InternetProtocol/ICMP.h"
#include "Stroika/Foundation/Time/Realtime.h"

#include "Stroika/Frameworks/NetworkMonitor/Ping.h"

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
using Stroika::Foundation::Common::DefaultNames;

namespace Thread = Execution::Thread;

using namespace WhyTheFuckIsMyNetworkSoSlow;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::Discovery;

namespace Ping = Stroika::Frameworks::NetworkMonitor::Ping;

/*
 ********************************************************************************
 ************************* Discovery::MeasurementSeries **************************
 ********************************************************************************
 */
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
    sb << "kind="sv << DefaultNames<Kind>::k.GetName (fKind);
    sb << ";interfaces="sv << members (fInterfaces);
    sb << ";networkAddresses="sv << members (fNetworkAddresses);
    sb << ";gateways="sv << members (fGateways);
    sb << ";gatewayHardwareAddresses="sv << members (fGatewayHardwareAddresses);
    sb << ";target="sv << fTarget.As<String> ();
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
    sb << ", Min-MS: "sv << fMinMS;
    sb << ", Average-MS: "sv << fAverageMS;
    sb << ", Max-MS: "sv << fMaxMS;
    sb << ", P95-MS: "sv << fP95MS;
    sb << ", Jitter-MS: "sv << fJitterMS;
    sb << "}"sv;
    return sb;
}

/*
 ********************************************************************************
 ************************** Discovery::MeasurementsMgr ***************************
 ********************************************************************************
 */
namespace {
    // the probe that finds the network holding the default route: toward a public host, with a TTL of 1
    constexpr InternetAddress       kDefaultRouteProbeTarget_{1, 1, 1, 1};
    constexpr Time::DurationSeconds kDefaultRouteProbeTimeout_{2s};

    Synchronized<MeasurementOptions>                                     sOptions_;
    unique_ptr<Execution::WaitableEvent>                                 sOptionsChanged_; // while the Activator exists
    Synchronized<Sequence<pair<MeasurementSeries, MeasurementInterval>>> sFinished_;
    Thread::Ptr                                                          sMeasurementsThread_;

    /*
     *  The round-trip times of a burst of probes to addr, in milliseconds - nullopt for each not answered - or nullopt if
     *  this process cannot probe at all: that needs raw ICMP sockets, so root on Linux and macOS (as the installed service
     *  is); Windows lets any process probe.
     */
    optional<Sequence<optional<double>>> Burst_ (const InternetAddress& addr, const MeasurementOptions& options)
    {
        optional<Ping::Pinger> pinger;
        try {
            pinger.emplace (addr, Ping::Options{.fTimeout = options.fProbeTimeout});
        }
        catch (const Thread::AbortException&) {
            Execution::ReThrow ();
        }
        catch (...) {
            static once_flag sWarned_;
            call_once (sWarned_, [] () {
                Logger::sThe.Log (Logger::eWarning, "Measurements: cannot probe ({}) - probing needs raw ICMP sockets: root, on Linux and macOS"_f,
                                  current_exception ());
            });
            return nullopt;
        }
        Sequence<optional<double>> result;
        for (unsigned int i = 0; i < options.fProbesPerBurst; ++i) {
            Time::TimePointSeconds start = Time::GetTickCount ();
            try {
                (void)pinger->RunOnce ();
                // timed here: Ping's own time comes from a timestamp in whole milliseconds
                result += (Time::GetTickCount () - start).count () * 1000;
            }
            catch (const Thread::AbortException&) {
                Execution::ReThrow ();
            }
            catch (...) {
                result += nullopt; // timed out, unreachable, ...
            }
            Execution::SleepUntil (start + options.fProbeSpacing);
        }
        return result;
    }

    double RoundToMicroseconds_ (double ms)
    {
        return round (ms * 1000) / 1000;
    }

    MeasurementInterval Summarize_ (const DateTime& start, chrono::seconds length, const Sequence<optional<double>>& rtts)
    {
        MeasurementInterval result{.fStart = start, .fLength = length, .fTried = static_cast<unsigned int> (rtts.size ())};
        vector<double>      answered;
        for (const optional<double>& r : rtts) {
            if (r) {
                answered.push_back (*r);
            }
        }
        result.fAnswered = static_cast<unsigned int> (answered.size ());
        if (not answered.empty ()) {
            ranges::sort (answered);
            result.fMinMS     = RoundToMicroseconds_ (answered.front ());
            result.fMaxMS     = RoundToMicroseconds_ (answered.back ());
            result.fAverageMS = RoundToMicroseconds_ (accumulate (answered.begin (), answered.end (), 0.0) / answered.size ());
            // nearest rank: the smallest at or above which 95% of the answers are
            result.fP95MS = RoundToMicroseconds_ (answered[static_cast<size_t> (ceil (0.95 * answered.size ())) - 1]);
        }
        // successive probes both answered
        double           changes{};
        unsigned int     nChanges{};
        optional<double> previous;
        for (const optional<double>& r : rtts) {
            if (r and previous) {
                changes += abs (*r - *previous);
                ++nChanges;
            }
            previous = r;
        }
        if (nChanges != 0) {
            result.fJitterMS = RoundToMicroseconds_ (changes / nChanges);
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
            (void)Ping::Pinger{kDefaultRouteProbeTarget_, Ping::Options{.fTimeout = kDefaultRouteProbeTimeout_}}.RunOnce (1);
        }
        catch (const Thread::AbortException&) {
            Execution::ReThrow ();
        }
        catch (const InternetProtocol::ICMP::V4::TTLExpiredException& e) {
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
     *  What to probe now: each network's gateways, and the public hosts through the network holding the default route -
     *  as options say, and over IPv4 only, as Stroika's Ping is (v3.0d25).
     */
    Sequence<MeasurementSeries> CurrentSeries_ (const MeasurementOptions& options)
    {
        Sequence<Network>            networks   = NetworksMgr::sThe.CollectActiveNetworks ();
        Collection<NetworkInterface> interfaces = NetworkInterfacesMgr::sThe.CollectAllNetworkInterfaces ();
        auto                         label      = [&] (MeasurementSeries::Kind kind, const Network& n, const InternetAddress& target) {
            Set<String> networkInterfaces;
            for (const NetworkInterface& i : interfaces) {
                if (n.fAttachedNetworkInterfaces.Contains (i.fGUID)) {
                    networkInterfaces += i.fInterfaceID;
                }
            }
            return MeasurementSeries{.fKind                     = kind,
                                     .fInterfaces               = networkInterfaces,
                                     .fNetworkAddresses         = n.fNetworkAddresses,
                                     .fGateways                 = n.fGateways,
                                     .fGatewayHardwareAddresses = n.fGatewayHardwareAddresses,
                                     .fTarget                   = target};
        };
        Sequence<MeasurementSeries> result;
        if (options.fGateways) {
            for (const Network& n : networks) {
                for (const InternetAddress& g : n.fGateways) {
                    if (g.GetAddressFamily () == InternetAddress::AddressFamily::V4) {
                        result += label (MeasurementSeries::Kind::eGateway, n, g);
                    }
                }
            }
        }
        if (options.fInternet and not options.fPublicHosts.empty ()) {
            if (optional<Network> n = DefaultRouteNetwork_ (networks)) {
                for (const InternetAddress& h : options.fPublicHosts) {
                    result += label (MeasurementSeries::Kind::eInternet, *n, h);
                }
            }
        }
        return result;
    }

    // the next interval's start: the next multiple of interval since the UNIX epoch, so on UTC boundaries
    DateTime NextIntervalStart_ (const DateTime& now, chrono::seconds interval)
    {
        time_t t = now.As<time_t> ();
        time_t i = interval.count ();
        return DateTime{(t / i + 1) * i};
    }

    void MeasurementsLoop_ ()
    {
        Debug::TraceContextBumper ctx{"Discovery::MeasurementsLoop_"};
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
                Sequence<MeasurementSeries> series = CurrentSeries_ (options);
                // the bursts at once, so an interval's probes all come from the same moment
                Synchronized<Sequence<pair<MeasurementSeries, MeasurementInterval>>> finished;
                Sequence<Thread::Ptr>                                                bursts;
                [[maybe_unused]] auto&&                                              cleanup = Execution::Finally ([&] () noexcept {
                    Thread::SuppressInterruptionInContext suppressInterruption; // must wait for them to finish
                    Thread::AbortAndWaitForDone (bursts);
                });
                for (const MeasurementSeries& s : series) {
                    bursts += Thread::New (
                        [&finished, &options, s, start] () {
                            if (optional<Sequence<optional<double>>> rtts = Burst_ (s.fTarget, options)) {
                                finished.rwget ()->Append (make_pair (s, Summarize_ (start, options.fInterval, *rtts)));
                            }
                        },
                        Thread::eAutoStart, "Measurement burst"sv);
                }
                for (const Thread::Ptr& t : bursts) {
                    t.Join ();
                }
                DbgTrace ("Measurements: {} of {} series measured, for the interval starting {}"_f, finished.cget ()->size (), series.size (), start);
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
}

Discovery::MeasurementsMgr::Activator::Activator ()
{
    DbgTrace ("Discovery::MeasurementsMgr::Activator::Activator: starting measurements"_f);
    Require (sMeasurementsThread_ == nullptr);
    sOptionsChanged_     = make_unique<Execution::WaitableEvent> ();
    sMeasurementsThread_ = Thread::New (MeasurementsLoop_, Thread::eAutoStart, "Measurements"sv);
}

Discovery::MeasurementsMgr::Activator::~Activator ()
{
    DbgTrace ("Discovery::MeasurementsMgr::Activator::~Activator: stopping measurements"_f);
    Require (sMeasurementsThread_ != nullptr);
    Execution::Thread::SuppressInterruptionInContext suppressInterruption; // must complete this abort and wait for done - this cannot abort/throw
    sMeasurementsThread_.AbortAndWaitForDone ();
    sMeasurementsThread_ = nullptr;
    sOptionsChanged_.reset ();
}

MeasurementsMgr MeasurementsMgr::sThe;

auto MeasurementsMgr::TakeFinishedIntervals () -> Sequence<pair<MeasurementSeries, MeasurementInterval>>
{
    Require (sMeasurementsThread_ != nullptr);
    auto                                                   finished = sFinished_.rwget ();
    Sequence<pair<MeasurementSeries, MeasurementInterval>> result   = finished.cref ();
    finished.rwref ().clear ();
    return result;
}

void MeasurementsMgr::SetOptions (const MeasurementOptions& options)
{
    Require (sMeasurementsThread_ != nullptr);
    Require (options.fInterval > 0s and chrono::hours{24} % options.fInterval == 0s);
    Require (options.fProbesPerBurst >= 1);
    Require ((options.fProbesPerBurst - 1) * options.fProbeSpacing + options.fProbeTimeout < options.fInterval);
    sOptions_.store (options);
    sOptionsChanged_->Set ();
}

MeasurementOptions MeasurementsMgr::GetOptions () const
{
    return sOptions_.load ();
}
