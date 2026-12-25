/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _WhyTheFuckIsMyNetworkSoSlow_BackendApp_Discovery_Measurements_h_
#define _WhyTheFuckIsMyNetworkSoSlow_BackendApp_Discovery_Measurements_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

#include <functional>
#include <optional>

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Common/Enumeration.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/IO/Network/CIDR.h"
#include "Stroika/Foundation/IO/Network/InternetAddress.h"
#include "Stroika/Foundation/Time/DateTime.h"
#include "Stroika/Foundation/Time/Realtime.h"

/**
 *  Measurements (Documentation/Design.md, "Measurements: the first slice"): every interval (5 minutes, unless the Settings
 *  say otherwise), a burst of probes along the path out of each network, each target's burst summarized as one interval,
 *  and a few timed DNS lookups;
 *  and every few seconds, this host's Wi-Fi and traffic counters read from the OS, each series' samples in an interval
 *  summarized the same way - held here until the database thread (IntegratedModel's DBAccess) stores them. Each series'
 *  samples of the last hour are kept too, in memory, for detail views. Like the rest of Discovery, no IDs: what a series
 *  measures is labeled by what was seen.
 */
namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::Discovery {

    using namespace Stroika::Foundation;

    using Characters::String;
    using Containers::Sequence;
    using Containers::Set;
    using IO::Network::CIDR;
    using IO::Network::InternetAddress;
    using Time::DateTime;

    /**
     *  What a measurement series measures, labeled by what was seen - as a snapshot is: rollup decides which device or
     *  network it belongs to. The observer (this WTF instance) is added when it is stored.
     */
    struct MeasurementSeries {
        /**
         *  What is measured, and so its unit
         */
        enum class Kind {
            eGateway,           ///< round-trip time to a network's gateway, ms
            eGatewayByLink,     ///< the same, over one of several links this host has to that network (wired and Wi-Fi), ms
            eISP,               ///< round-trip time to the ISP's first router: the first public address past the gateway, ms
            eInternet,          ///< round-trip time to a public host, through the network holding the default route, ms
            eDevice,            ///< round-trip time to a device the user watches, at an address it has now, ms
            eDNS,               ///< time to look up a made-up name, which no cache knows - the DNS server must ask others, ms
            eDNSPopular,        ///< time to look up a name many use, which the OS or the DNS server often has cached, ms
            eWiFiSignalQuality, ///< a Wi-Fi interface's signal quality, % (0 is -100 dBm, 100 is -50 dBm)
            eWiFiReceiveRate,   ///< a Wi-Fi interface's receive link rate, bit/s
            eWiFiTransmitRate,  ///< a Wi-Fi interface's transmit link rate, bit/s
            eBytesReceived,     ///< an interface's bytes received, per second
            eBytesSent,         ///< an interface's bytes sent, per second
            eErrors,            ///< an interface's receive and transmit errors, per second
            ePacketsDropped,    ///< an interface's packets dropped, per second
            eTCPRetransmits,    ///< this host's TCP segments retransmitted, per second
        };
        friend constexpr Stroika::Foundation::Common::EnumBounds<Kind> EnumBoundsOf (Kind)
        {
            return {Kind::eGateway, Kind::eTCPRetransmits};
        }
        friend Stroika::Foundation::Common::StroikaNaming          EnumNamingRule (Kind);
        friend constexpr Stroika::Foundation::Common::EnumNameText EnumeratorName (Kind e, Stroika::Foundation::Common::EnumNameText byRule)
        {
            switch (e) {
                case Kind::eGatewayByLink:
                    return "Gateway-By-Link";
                case Kind::eDNSPopular:
                    return "DNS-Popular";
                case Kind::eWiFiSignalQuality:
                    return "WiFi-Signal-Quality";
                case Kind::eWiFiReceiveRate:
                    return "WiFi-Receive-Rate";
                case Kind::eWiFiTransmitRate:
                    return "WiFi-Transmit-Rate";
                case Kind::eBytesReceived:
                    return "Bytes-Received";
                case Kind::eBytesSent:
                    return "Bytes-Sent";
                case Kind::ePacketsDropped:
                    return "Packets-Dropped";
                case Kind::eTCPRetransmits:
                    return "TCP-Retransmits";
                default:
                    return byRule;
            }
        }
        Kind                      fKind{};
        Set<String>               fInterfaces;       ///< the network's interfaces (or the one interface read), by the IDs the OS gives them
        Set<CIDR>                 fNetworkAddresses; ///< the network as seen: its address ranges,
        Set<InternetAddress>      fGateways;         ///< its gateways,
        Set<String>               fGatewayHardwareAddresses; ///< and their hardware addresses
        optional<InternetAddress> fTarget;                   ///< what is probed - none for DNS lookups, and what is read from the OS
        optional<String>          fTargetHardwareAddress;    ///< for Wi-Fi, the access point's (its BSSID)
        optional<String>          fSSID;                     ///< for Wi-Fi, the network's name

        bool operator== (const MeasurementSeries&) const = default;

        /**
         *  A round-trip time, timed from probes - not read from the OS
         */
        nonvirtual bool IsProbed () const;

        /**
         *  The time DNS lookups take
         */
        nonvirtual bool IsDNS () const;

        /**
         *  The label as text, the same whatever order its sets hold their members in
         */
        nonvirtual String GetCanonicalText () const;

        /**
         *  @see Characters::ToString ()
         */
        nonvirtual String ToString () const;
    };

    /**
     *  One series' interval, summarized: its burst of probes, or the samples read in it. The values are in the series'
     *  unit (MeasurementSeries::Kind), and missing when nothing was answered.
     */
    struct MeasurementInterval {
        DateTime         fStart;      ///< UTC, on an interval boundary
        chrono::seconds  fLength;     ///< the interval, as MeasurementOptions had it when this one started
        unsigned int     fTried{};    ///< probes sent, or samples read
        unsigned int     fAnswered{}; ///< probes answered, or samples that gave a value
        optional<double> fMin;
        optional<double> fAverage;
        optional<double> fMax;
        optional<double> fP95;
        optional<double> fJitter; ///< probed series only: the average change between successive round-trip times - what calls feel

        /**
         *  @see Characters::ToString ()
         */
        nonvirtual String ToString () const;
    };

    /**
     *  One sample of a series: a probe's round-trip time, or a value read from the OS - missing when not answered (or a
     *  value the OS did not give)
     */
    struct MeasurementSample {
        DateTime         fAt; ///< UTC: when the probe was sent, or the value read
        optional<double> fValue;

        bool operator== (const MeasurementSample&) const = default;
    };

    /**
     *  What to measure, and how often - the defaults are what is measured until SetOptions says otherwise
     */
    struct MeasurementOptions {
        bool fGateways{true};             ///< each network's (IPv4) gateways - and over each link to it, where this host has several
        bool fISP{true};                  ///< the ISP's first router, past the gateway of the network holding the default route
        bool fInternet{true};             ///< the public hosts, through the network holding the default route
        bool fDNS{true};                  ///< how long DNS lookups take, through the OS's resolver
        bool fWiFi{true};                 ///< each Wi-Fi interface's signal quality and link rates, read from the OS
        bool fTraffic{true};              ///< each interface's bytes, errors and drops, and this host's TCP retransmits, read from the OS
        bool fWatchedDevices{true};       ///< the devices the user watches, at the addresses each has now (SetWatchedDeviceAddresses)
        bool fAutomaticPublicHosts{true}; ///< probe three well-known public hosts, chosen for the network by which answer there
        Sequence<InternetAddress> fPublicHosts;    ///< and these
        chrono::seconds           fInterval{5min}; ///< how often a burst starts, on UTC boundaries; each is summarized as one interval
        unsigned int              fProbesPerBurst{20};
        Time::DurationSeconds     fProbeSpacing{1s};
        Time::DurationSeconds     fProbeTimeout{2s};
        Time::DurationSeconds     fSampleInterval{10s}; ///< how often Wi-Fi and traffic are read
    };

    /**
     *  Public APIs fully <a href='ThirdPartyComponents/Stroika/StroikaRoot/Documentation/Thread-Safety.md#Internally-Synchronized-Thread-Safety'>Internally-Synchronized-Thread-Safety</a>
     *
     *  Only legal to call while its Activator exists (checked with assertions).
     */
    class MeasurementsMgr {
    public:
        MeasurementsMgr ()                       = default;
        MeasurementsMgr (const MeasurementsMgr&) = delete;

    public:
        /**
         *  At most one such object may exist. When it does, the MeasurementsMgr is active, and probing.
         */
        struct Activator {
            Activator ();
            ~Activator ();
        };

    public:
        /**
         *  The intervals finished since the last call, with their series - each handed over once.
         */
        nonvirtual Sequence<pair<MeasurementSeries, MeasurementInterval>> TakeFinishedIntervals ();

    public:
        /**
         *  Used from the next interval on; a burst in progress finishes as it began.
         *
         *  \req fInterval divides a day, and is longer than a burst - (fProbesPerBurst - 1) * fProbeSpacing + fProbeTimeout
         *  \req fSampleInterval is positive, and no longer than fInterval
         */
        nonvirtual void SetOptions (const MeasurementOptions& options);

    public:
        /**
         *  The options set last (the defaults, until SetOptions is first called)
         */
        nonvirtual MeasurementOptions GetOptions () const;

    public:
        /**
         *  Where the addresses of the devices the user watches come from - called at each burst; none while it is nullptr,
         *  as it starts. Discovery has no user settings: IntegratedModel, which has, sets it, and clears it before what it
         *  calls goes away - this waits for a call in progress. A call that throws gives none that time. Legal whether or
         *  not the Activator exists.
         */
        nonvirtual void SetWatchedDeviceAddresses (const std::function<Set<InternetAddress> ()>& addresses);

    public:
        /**
         *  How long GetRecentSamples keeps a sample
         */
        static constexpr Time::DurationSeconds kRecentSamplesKept{1h};

    public:
        /**
         *  Each series' samples of the last kRecentSamplesKept, oldest first - the interval in progress's too. In memory
         *  only: none from before this run.
         */
        nonvirtual Sequence<pair<MeasurementSeries, Sequence<MeasurementSample>>> GetRecentSamples () const;

    public:
        static MeasurementsMgr sThe;
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Measurements.inl"

#endif /*_WhyTheFuckIsMyNetworkSoSlow_BackendApp_Discovery_Measurements_h_*/
