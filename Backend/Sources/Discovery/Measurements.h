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

/**
 *  Measurements (Documentation/Design.md, "Measurements: the first slice"): every 5 minutes, a burst of probes along the
 *  path out of each network, each target's burst summarized as one interval - held here until the database thread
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
        DateTime         fStart; ///< UTC, on an interval boundary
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
         *  How often a burst of probes starts (on UTC boundaries), and the interval each is summarized as
         */
        static constexpr chrono::seconds kInterval{5min};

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
