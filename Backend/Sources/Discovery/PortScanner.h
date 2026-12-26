/*
* Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
*/
#ifndef _WhyTheFuckIsMyNetworkSoSlow_BackendApp_Discovery_PortScanner_h_
#define _WhyTheFuckIsMyNetworkSoSlow_BackendApp_Discovery_PortScanner_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/IO/Network/InternetAddress.h"

#include "../WebServices/Model.h"

/**
 */

namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::Discovery {

    using Characters::String;
    using Containers::Sequence;
    using Containers::Set;

    // @todo add list of SCANNED ports, ToString () method
    struct PortScanResults {
        //Set<uint16_t> fKnownOpenPorts;
        bool        fIncludesTCP{false};
        bool        fIncludesUDP{false};
        bool        fIncludedICMP{false};
        Set<String> fDiscoveredOpenPorts; // in format tcp:80, or icmp:8, or udp:4040

        // later return other inferred results from scan, like Server: headers etc..
    };

    struct ScanOptions {
        enum Style {
            eQuick,
            eBasic,
            eRandomBasicOne,
            eFull
        };
        optional<Style> fStyle;

        /**
         *  Check these TCP ports too, whatever the style.
         */
        Set<IO::Network::PortType> fAlso;
    };

    /**
     *  iPhones and iPads (and Apple TVs) listen on this TCP port, for a computer to sync with - and mostly on no other.
     */
    constexpr IO::Network::PortType kAppleDeviceSyncPort{62078};

    /**
     *  Don't throw on network errors, just report back a set of successfully scanned (known now open) ports.
     */
    PortScanResults ScanPorts (const IO::Network::InternetAddress& ia, const optional<ScanOptions>& options = nullopt);

    /**
     *  Pings' round-trip times in milliseconds, oldest first: nullopt for one not answered.
     */
    using PingTimes = Sequence<optional<double>>;

    /**
     *  Ping ia count times, a quarter of a second apart - but just once if that one is not answered, as most often nothing is
     *  there. Empty if this process cannot ping at all (@see Frameworks::NetworkMonitor::Ping::Pinger).
     */
    PingTimes PingRepeatedly (const IO::Network::InternetAddress& ia, unsigned int count);

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "PortScanner.inl"

#endif /*_WhyTheFuckIsMyNetworkSoSlow_BackendApp_Discovery_PortScanner_h_*/
