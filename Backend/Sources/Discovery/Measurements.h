/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _WhyTheFuckIsMyNetworkSoSlow_BackendApp_Discovery_Measurements_h_
#define _WhyTheFuckIsMyNetworkSoSlow_BackendApp_Discovery_Measurements_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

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
 *  say otherwise), a burst of probes along the path out of each network, each target's burst summarized as one interval -
 *  held here until the database thread
 *  (IntegratedModel's DBAccess) stores it. Like the rest of Discovery, no IDs: what a series measures is labeled by what
 *  was seen.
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
        enum class Kind {
            eGateway,  ///< round-trip time to a network's gateway
            eInternet, ///< round-trip time to a public host, through the network holding the default route

            Stroika_Define_Enum_Bounds (eGateway, eInternet)
        };
        Kind                 fKind{};
        Set<String>          fInterfaces;               ///< the network's interfaces, by the IDs the OS gives them
        Set<CIDR>            fNetworkAddresses;         ///< the network as seen: its address ranges,
        Set<InternetAddress> fGateways;                 ///< its gateways,
        Set<String>          fGatewayHardwareAddresses; ///< and their hardware addresses
        InternetAddress      fTarget;

        bool operator== (const MeasurementSeries&) const = default;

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
     *  One series' interval: a burst of probes, summarized. Round-trip times are in milliseconds, and missing when no
     *  probe was answered.
     */
    struct MeasurementInterval {
        DateTime         fStart;  ///< UTC, on an interval boundary
        chrono::seconds  fLength; ///< the interval, as MeasurementOptions had it when this one started
        unsigned int     fTried{};
        unsigned int     fAnswered{};
        optional<double> fMinMS;
        optional<double> fAverageMS;
        optional<double> fMaxMS;
        optional<double> fP95MS;
        optional<double> fJitterMS; ///< the average change between successive round-trip times - what calls feel

        /**
         *  @see Characters::ToString ()
         */
        nonvirtual String ToString () const;
    };

    /**
     *  What to measure, and how often - the defaults are what is measured until SetOptions says otherwise
     */
    struct MeasurementOptions {
        bool                      fGateways{true}; ///< each network's (IPv4) gateways
        bool                      fInternet{true}; ///< fPublicHosts, through the network holding the default route
        Sequence<InternetAddress> fPublicHosts{InternetAddress{1, 1, 1, 1}, InternetAddress{8, 8, 8, 8}, InternetAddress{9, 9, 9, 9}};
        chrono::seconds           fInterval{5min}; ///< how often a burst starts, on UTC boundaries; each is summarized as one interval
        unsigned int              fProbesPerBurst{20};
        Time::DurationSeconds     fProbeSpacing{1s};
        Time::DurationSeconds     fProbeTimeout{2s};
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
         */
        nonvirtual void SetOptions (const MeasurementOptions& options);

    public:
        /**
         *  The options set last (the defaults, until SetOptions is first called)
         */
        nonvirtual MeasurementOptions GetOptions () const;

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
