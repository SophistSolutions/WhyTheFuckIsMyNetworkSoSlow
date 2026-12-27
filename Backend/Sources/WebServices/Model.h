/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _WhyTheFuckIsMyNetworkSoSlow_BackendApp_WebServices_Model_h_
#define _WhyTheFuckIsMyNetworkSoSlow_BackendApp_WebServices_Model_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

#if defined(__cpp_impl_three_way_comparison)
#include <compare>
#endif

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Common/Version.h"
#include "Stroika/Foundation/Containers/KeyedCollection.h"
#include "Stroika/Foundation/Containers/Mapping.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/DataExchange/ObjectVariantMapper.h"
#include "Stroika/Foundation/IO/Network/CIDR.h"
#include "Stroika/Foundation/IO/Network/Interface.h"
#include "Stroika/Foundation/IO/Network/InternetAddress.h"
#include "Stroika/Foundation/IO/Network/URI.h"
#include "Stroika/Foundation/Time/DateTime.h"
#include "Stroika/Foundation/Time/Duration.h"

#include "../Common/GeoLocation.h"
#include "../Common/InternetServiceProvider.h"
#include "../Common/PrioritizedName.h"

/**
 *
 */
namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model {

    using namespace Stroika::Foundation;
    using Characters::String;
    using Containers::KeyedCollection;
    using Containers::Mapping;
    using Containers::Sequence;
    using Containers::Set;
    using Containers::SortedCollection;
    using IO::Network::CIDR;
    using IO::Network::InternetAddress;
    using IO::Network::URI;
    using Math::CommonStatistics;
    using Stroika::Foundation::Common::GUID;
    using Stroika::Foundation::Common::Version;
    using Time::DateTime;
    using Time::Duration;
    using Traversal::Range;

    /**
     * @brief  
     * 
     */
    struct HealthStatus {
        bool fOK{false};

        optional<Sequence<String>> fWarnings;

        nonvirtual String ToString () const;

        static const DataExchange::ObjectVariantMapper kMapper;
    };

    /**
     */
    struct OperatingSystem {
        /**
         *  Open enum, but basic names are:
         *      o   Linux
         *      o   Windows
         *      o   MacOS
         *      o   BSD
         *      o   Unix            (for cases not BSD or Linux)
         *      o   iOS             (an iPhone or iPad)
         *      o   Android
         */
        optional<String> fMajorOSCategory;

        /**
         *  For Linux, try to show distribution.
         *  e.g. "Ubuntu 18.04", "Red-Hat 9", "Windows 10 Version 1809 (OS Build 17763.349)", "Linux (unknown)"
         */
        optional<String> fFullVersionedOSName;

        auto operator<=> (const OperatingSystem&) const = default;

        /**
         *  @see Characters::ToString ();
         */
        nonvirtual String ToString () const;

        static const DataExchange::ObjectVariantMapper kMapper;
    };

    struct Manufacturer {
        optional<String> fShortName;
        optional<String> fFullName;
        optional<URI>    fWebSiteURL;

        bool Contains (const String& name)
        {
            if (fShortName and fShortName->Contains (name, Characters::CompareOptions::eCaseInsensitive)) {
                return true;
            }
            if (fFullName and fFullName->Contains (name, Characters::CompareOptions::eCaseInsensitive)) {
                return true;
            }
            return false;
        }

        auto operator<=> (const Manufacturer&) const = default;

        /**
         *  @see Characters::ToString ();
         */
        nonvirtual String ToString () const;

        static const DataExchange::ObjectVariantMapper kMapper;
    };

    /**
     *  This roughly mimics the Stroika class IO::Network::Interface, or what you would see 
     *  returned on windows ipconfig/all, or unix "ip link show"
     */
    struct NetworkInterface {
        NetworkInterface ()                            = default;
        NetworkInterface (const NetworkInterface& src) = default;

        using SystemIDType = IO::Network::Interface::SystemIDType;

        /**
         *  GUID for this interface - MANUFACTURED by WTF (really database layer)
         */
        GUID fID;

        /**
         *  \brief platformInterfaceID
         *
         * @see IO::Network::Interface::fInterfaceID
         *
         *      UNIX:
         *          interface name - e.g. eth0 - in the first column reported in ifconfig.
         *
         *      WINDOWS:
         *          IP_ADAPTER_ADDRESSES::fAdapterName
         *
         *          This is interface AdapterName, which is not particularly printable (usualy a GUID)
         */
        SystemIDType fInternalInterfaceID;

        /**
         * @see IO::Network::Interface::fFriendlyName
         */
        String fFriendlyName;

        /**
        * @see IO::Network::Interface::fDescription
         */
        optional<String> fDescription;

        /**
        * @see IO::Network::Interface::Type
         */
        using Type = IO::Network::Interface::Type;

        /**
        * @see IO::Network::Interface::fType
         */
        optional<Type> fType;

        /**
        * @see IO::Network::Interface::fHostInternal
         */
        optional<bool> fHostInternal;

        /**
        * @see IO::Network::Interface::fHardwareAddress
         */
        optional<String> fHardwareAddress;

        /**
        * @see IO::Network::Interface::fTransmitSpeedBaud
         */
        optional<uint64_t> fTransmitSpeedBaud;

        /**
        * @see IO::Network::Interface::fReceiveLinkSpeedBaud
         */
        optional<uint64_t> fReceiveLinkSpeedBaud;

        /**
         */
        using WirelessInfo = IO::Network::Interface::WirelessInfo;

        /**
        * @see IO::Network::Interface::fWirelessInfo
         */
        optional<WirelessInfo> fWirelessInfo;

        /**
         */
        using Bindings = IO::Network::Interface::Bindings;

        /**
        * @see IO::Network::Interface::fBindings
         */
        Bindings fBindings;

        /**
        * @see IO::Network::Interface::fGateways
         */
        optional<Containers::Sequence<InternetAddress>> fGateways;

        /**
        * @see IO::Network::Interface::fDNSServers
         */
        optional<Containers::Sequence<InternetAddress>> fDNSServers;

        /**
        * @see IO::Network::Interface::Status
         */
        using Status = IO::Network::Interface::Status;

        /**
        * @see IO::Network::Interface::fStatus
         */
        optional<Containers::Set<Status>> fStatus;

        /**
         *  This information is not stored, or settable, but some WSAPI interfaces may return this information.
         *  If provided, this set will typically have a single member.
         */
        optional<Set<GUID>> fAttachedToDevices;

        /**
         * This NetworkInterface summary represents an aggregation of the following NetworkInterface objects.
         */
        optional<Set<GUID>> fAggregatesReversibly;

        /**
         *  So far NYI, but idea is we automatically rollup some old stuff and store that as a new record in the DB.
         */
        optional<Set<GUID>> fAggregatesIrreversibly;

#if qStroika_Foundation_Debug_AssertionsChecked
        optional<Mapping<String, DataExchange::VariantValue>> fDebugProps;
#endif

        /**
         *  @see Characters::ToString ();
         */
        nonvirtual String ToString () const;

        static const DataExchange::ObjectVariantMapper kMapper;

        /**
         *  previousRollupNetworkInterface (if any) with instanceNetwork2Add added to its fAggregatesReversibly. The rollup shows
         *  what the interface merged in last says, where it says anything:
         *      o   fDescription
         *      o   fFriendlyName
         *      o   fHardwareAddress
         *      o   fInternalInterfaceID
         *      o   fType
         *
         *  fStatus is not merged here: it is the status now, which RolledUpNetworkInterfaces sets from the members this
         *  machine has now.
         *
         *  The ID is previousRollupNetworkInterface's: a new rollup's is the caller's to set.
         */
        static NetworkInterface Rollup (const optional<NetworkInterface>& previousRollupNetworkInterface, const NetworkInterface& instanceNetwork2Add);
    };

    namespace Private_ {
        struct NetworkInterface_Key_Extractor_ {
            GUID operator() (const NetworkInterface& t) const
            {
                return t.fID;
            };
        };
    }
    /**
     *  \brief NetworkInterfaceCollection = KeyedCollection<NetworkInterface by ID>
     */
    using NetworkInterfaceCollection =
        Containers::KeyedCollection<NetworkInterface, GUID, Containers::KeyedCollectionSupport::DefaultTraits<NetworkInterface, GUID, Private_::NetworkInterface_Key_Extractor_>>;

    /**
     */
    struct Network {

        /**
         */
        Network ()                   = default;
        Network (Network&& src)      = default;
        Network (const Network& src) = default;
        explicit Network (const Set<CIDR>& nas);

        nonvirtual Network& operator= (Network&& rhs)      = default;
        nonvirtual Network& operator= (const Network& rhs) = default;

        /**
         *  WTF allocated ID (copies from discovery layer or ?? for rollups)
         */
        GUID fID;

        /**
         */
        Common::PrioritizedNames fNames;

        /*
         * This list of addresses will typically have one IPV4 and one IPV6 address
         */
        Set<CIDR> fNetworkAddresses;

        /**
         */
        Set<GUID> fAttachedInterfaces;

        /**
         *  Once used Sequence<> instead of Set<>, because for some purposes, order matters. But for the most part, not
         *  how we treat gateways, so ignore order, and use Set<>
         */
        Set<InternetAddress> fGateways;

        /**
         *  hardware addresses of all gateways on this network: what identifies an Ethernet or Wi-Fi network
         *  (Documentation/Design.md, "Matching").
         */
        Set<String> fGatewayHardwareAddresses;

        /**
         *  Could be Sequence<> instead of Set<> because order matters for DNS servers. But use set cuz we don't lookup
         *  and we could easily combine from different sources. Set good enuf for now.
         */
        Set<InternetAddress> fDNSServers;

        // PROBABLY identify same network - by default - as hash of default gateway's macaddr - or at least look at that to compare...
        // though that doesn't quite work cuz if you change router, you need o call it the same network.... It's just a big clue... Not sure how
        // best to deal with this fuzzy identity notion

        // @todo add SSIDs here - as a good hint in identenifying same network

        // whatsmyip
        optional<Set<InternetAddress>> fExternalAddresses;

        /**
         */
        optional<Common::GEOLocationInformation> fGEOLocInformation;

        /**
         */
        optional<Common::InternetServiceProvider> fInternetServiceProvider;

        /**
         *   NOTE - COULD USE DisjointRange<> - WOULD make more sense but maybe not worth the work
         */
        Range<DateTime> fSeen;

        /**
         * This network summary represents an aggregation of the following network objects.
         */
        optional<Set<GUID>> fAggregatesReversibly;

        /**
         *  So far NYI, but idea is we automatically rollup some old stuff and store that as a new record in the DB.
         */
        optional<Set<GUID>> fAggregatesIrreversibly;

        /**
         *  The attributes that tell a network apart from others - Documentation/Design.md's Matching rules, which pick them
         *  by the link type of the interfaces it is seen through.
         */
        enum class IdentifiedBy {
            eGatewayHardwareAddress, ///< Ethernet or Wi-Fi: its gateway's MAC
            /**
             *  Ethernet or Wi-Fi, but its gateway's MAC was never seen (a gateway that never answers ARP): so another network
             *  with the same address range and gateway - and no external address known to tell them apart - is counted as
             *  this one. The UI marks such a network.
             */
            eAddressRangeAndGateway,
            eAddressRangeGatewayAndInterface, ///< a tunnel, PPP, cellular: no gateway MAC to see
            eAddressRangeAndInterface,        ///< no gateway: Hyper-V, WSL, a direct link
            eInterface,                       ///< a host-internal network (a docker bridge, say): all seen through its interface
        };
        friend constexpr Stroika::Foundation::Common::EnumBounds<IdentifiedBy> EnumBoundsOf (IdentifiedBy)
        {
            return {IdentifiedBy::eGatewayHardwareAddress, IdentifiedBy::eInterface};
        }
        friend Stroika::Foundation::Common::StroikaNaming EnumNamingRule (IdentifiedBy);
        friend constexpr Stroika::Foundation::Common::EnumNameText EnumeratorName (IdentifiedBy e, Stroika::Foundation::Common::EnumNameText byRule)
        {
            switch (e) {
                case IdentifiedBy::eGatewayHardwareAddress:
                    return "Gateway-Hardware-Address";
                case IdentifiedBy::eAddressRangeAndGateway:
                    return "Address-Range-And-Gateway";
                case IdentifiedBy::eAddressRangeGatewayAndInterface:
                    return "Address-Range-Gateway-And-Interface";
                case IdentifiedBy::eAddressRangeAndInterface:
                    return "Address-Range-And-Interface";
                default:
                    return byRule;
            }
        }

        /**
         *  Set on a rolled up network only, by the rollup - not stored in the database.
         */
        optional<IdentifiedBy> fIdentifiedBy;

        /**
         * per network settings specified externally (typically GUI user edit)
         */
        struct UserOverridesType {
            /**
             */
            optional<String> fName;

            /**
             */
            optional<Set<String>> fTags;

            /**
             * @todo consider but probably interpret the text as markdown.
             */
            optional<String> fNotes;

            // AddFingerprint/RemoveFingerprint/AddID/RemoveID optional<set<guid>>> here so user can customize what gets rolled into this net.

            // LOSE NEGATIVE RULES - DONT THIS OR THAT - ONLY INCLUDE POSITIVE RULES CUZ THEN CLEAR HOW TO RESOLVE CONFLICTS

            /**
             *  The IDs of rolled up networks this one includes - merged into it: each such ID then names this network.
             */
            optional<Set<GUID>>   fAggregateNetworks;
            optional<Set<String>> fAggregateGatewayHardwareAddresses;

            /**
             *  The IDs of rolled up network interfaces: a network seen only through them is merged into this one.
             */
            optional<Set<GUID>> fAggregateNetworkInterfaces;

            bool operator== (const UserOverridesType&) const = default;

            nonvirtual bool IsNonTrivial () const;

            /**
             *  @see Characters::ToString ();
             */
            nonvirtual String ToString () const;

            static const DataExchange::ObjectVariantMapper kMapper;
        };

        /**
         */
        optional<UserOverridesType> fUserOverrides;

#if qStroika_Foundation_Debug_AssertionsChecked
        optional<Mapping<String, DataExchange::VariantValue>> fDebugProps;
#endif

        /**
         *  @see Characters::ToString ();
         */
        nonvirtual String ToString () const;

        static const DataExchange::ObjectVariantMapper kMapper;

        static Network Merge (const Network& baseNetwork, const Network& priorityNetwork);
        static Network Rollup (const Network& rollupNetwork, const Network& instanceNetwork2Add);
    };

    namespace Private_ {
        struct Network_Key_Extractor_ {
            GUID operator() (const Network& t) const
            {
                return t.fID;
            };
        };
    }
    /**
     *  \brief NetworkCollection = KeyedCollection<Network by ID>
     */
    using NetworkCollection =
        KeyedCollection<Network, GUID, Containers::KeyedCollectionSupport::DefaultTraits<Network, GUID, Private_::Network_Key_Extractor_>>;

    /**
     * Subset of (interesting) intformation about a Network (wrt its attachment to a device)
     */
    struct NetworkAttachmentInfo {
        Set<String>               hardwareAddresses;
        Sequence<InternetAddress> localAddresses; // bound addresses (this machine @ this address)

        nonvirtual String ToString () const;
    };

    /**
     */
    struct Device {

        Device ()                         = default;
        Device (const Device&)            = default;
        Device (Device&&)                 = default;
        Device& operator= (const Device&) = default;
        Device& operator= (Device&&)      = default;

        /**
         *  fID comes from discovery layer (matches id from there if snapshot) or from rollup code.
         */
        GUID fID;

        Common::PrioritizedNames fNames;

        /**
         */
        enum class DeviceType {
            eMediaPlayer,
            eNetworkAttachedStorage,
            eNetworkInfrastructure,
            ePC,
            ePhone,
            ePrinter,
            eRouter,
            eSpeaker,
            eTablet,
            eTV,
            eVirtualMachine,
            eWTFCollector,
        };
        friend constexpr Stroika::Foundation::Common::EnumBounds<DeviceType> EnumBoundsOf (DeviceType)
        {
            return {DeviceType::eMediaPlayer, DeviceType::eWTFCollector};
        }
        friend Stroika::Foundation::Common::StroikaNaming EnumNamingRule (DeviceType);
        friend constexpr Stroika::Foundation::Common::EnumNameText EnumeratorName (DeviceType e, Stroika::Foundation::Common::EnumNameText byRule)
        {
            switch (e) {
                case DeviceType::eMediaPlayer:
                    return "Media-Player";
                case DeviceType::eNetworkAttachedStorage:
                    return "Network-Attached-Storage";
                case DeviceType::eNetworkInfrastructure:
                    return "Network-Infrastructure";
                case DeviceType::ePC:
                    return "Personal-Computer";
                case DeviceType::eVirtualMachine:
                    return "Virtual-Machine";
                case DeviceType::eWTFCollector:
                    return "WTFIMNSS-Collector";
                default:
                    return byRule;
            }
        }

        /**
         *  missing is unknown type of device
         */
        optional<Set<DeviceType>> fTypes;

        /**
         */
        optional<URI> fIcon;

        /**
         *  Basically this is a datetime range, but we keep a separate one for each way of being seen.
         */
        struct SeenType {
            optional<Range<DateTime>> fARP;
            optional<Range<DateTime>> fCollector;
            optional<Range<DateTime>> fICMP;
            optional<Range<DateTime>> fTCP;
            optional<Range<DateTime>> fUDP;

            /**
             * Combine (union bounds) all the ranges.
             */
            nonvirtual optional<Range<DateTime>> EverSeen () const;

            /**
             *  @see Characters::ToString ();
             */
            nonvirtual String ToString () const;

            static const DataExchange::ObjectVariantMapper kMapper;
        };

        /**
         */
        SeenType fSeen;

        /**
         */
        optional<Manufacturer> fManufacturer;

        /**
         */
        Mapping<GUID, NetworkAttachmentInfo> fAttachedNetworks;

        /**
         *  Ports can be open with a number of different protocols. Examples include:
         *      tcp:80,
         *      udp:3451
         *      icmp: 8     (refers to message type 8)
         * 
         *  This is a loose notion of port because ICMP doesn't truely have ports, but message types
         */
        optional<Set<String>> fOpenPorts;

        /**
         *  How the device answered WTF's latest pings of one of its addresses. Only pings sent over a wire count, so that the
         *  times tell how the device itself is connected: one on a wire answers in well under a millisecond, at least at times,
         *  and hardly ever takes long.
         */
        struct PingsType {
            unsigned int     fSent{};
            unsigned int     fAnswered{};
            optional<double> fMin; ///< the quickest answer, in milliseconds - none, if none came
            optional<double> fP90; ///< the 90th percentile: only a tenth took longer

            static const DataExchange::ObjectVariantMapper kMapper;
        };

        /**
         *  By address - none pinged so, missing
         */
        optional<Mapping<InternetAddress, PingsType>> fPings;

        /**
         *  This comes from the SSDP presentation url. Its a URL which can be used by a UI and web-browser to
         * 'open' the device and view/control it.
         */
        optional<URI> fPresentationURL;

        /**
         *  This generally applies to 'this computer', but when we merge data across devices, we can see multiple devices with multiple interfaces.
         *  You can use this to lookup details about wireless connections etc, associated with each network interface.
         */
        optional<Set<GUID>> fAttachedNetworkInterfaces;

        optional<OperatingSystem> fOperatingSystem;

        /**
         * This device summary represents an aggregation of the following device objects.
         */
        optional<Set<GUID>> fAggregatesReversibly;

        /**
         *  So far NYI, but idea is we automatically rollup some old stuff and store that as a new record in the DB.
         */
        optional<Set<GUID>> fAggregatesIrreversibly;

        /**
         * per device settings specified externally (typically GUI user edit)
         */
        struct UserOverridesType {
            /**
             */
            optional<String> fName;

            /**
             */
            optional<Set<String>> fTags;

            /**
             * @todo consider but probably interpret the text as markdown.
             */
            optional<String> fNotes;

            /**
             *  Probed with every burst, as a gateway is (Settings' watchedDevices), at the addresses it has now: true, or
             *  missing
             */
            optional<bool> fWatch;

            /**
             *  How a device is on the network
             */
            enum class Connection {
                eWired,
                eWiFi,
                eBoth,        ///< a wire and Wi-Fi, each with an address of its own
                eAccessPoint, ///< it gives out the Wi-Fi others are on
            };
            friend constexpr Stroika::Foundation::Common::EnumBounds<Connection> EnumBoundsOf (Connection)
            {
                return {Connection::eWired, Connection::eAccessPoint};
            }
            friend Stroika::Foundation::Common::StroikaNaming EnumNamingRule (Connection);
            friend constexpr Stroika::Foundation::Common::EnumNameText EnumeratorName (Connection e, Stroika::Foundation::Common::EnumNameText byRule)
            {
                switch (e) {
                    case Connection::eWiFi:
                        return "Wi-Fi";
                    case Connection::eAccessPoint:
                        return "Access-Point";
                    default:
                        return byRule;
                }
            }

            /**
             *  What the user says it is: missing, WTF guesses - from its ping times, maker and names
             */
            optional<Connection> fConnection;

            // /AddID/RemoveID optional<set<guid>>> here so user can customize what gets rolled into this device.
            optional<Set<GUID>> fAggregateDevices;

            // Automatically merge into this device anything with the given device hardware address
            optional<Set<String>> fAggregateDeviceHardwareAddresses;

            bool operator== (const UserOverridesType&) const = default;

            nonvirtual bool IsNonTrivial () const;

            /**
             *  @see Characters::ToString ();
             */
            nonvirtual String ToString () const;

            static const DataExchange::ObjectVariantMapper kMapper;
        };

        /**
         */
        optional<UserOverridesType> fUserOverrides;

#if qStroika_Foundation_Debug_AssertionsChecked
        optional<Mapping<String, DataExchange::VariantValue>> fDebugProps;
#endif

        /**
         *  Combine from all network interfaces.
         */
        nonvirtual Set<String> GetHardwareAddresses () const;

        /**
         *  Combine from all network interfaces.
         */
        nonvirtual Set<InternetAddress> GetInternetAddresses () const;

        nonvirtual String ToString () const;

        static const DataExchange::ObjectVariantMapper kMapper;

        /**
         * \brief  Merge data from two device objects, but the second one, where they have conflicts, takes precedence (that includes the ID).
         */
        static Device Merge (const Device& baseDevice, const Device& priorityDevice);

        /**
         * \brief  Combine two device objects, but track the original IDs. LHS sb the one from previous rollups.
         */
        static Device Rollup (const Device& rollupDevice, const Device& instanceDevice2Add);
    };

    namespace Private_ {
        struct Device_Key_Extractor_ {
            GUID operator() (const Device& t) const
            {
                return t.fID;
            };
        };
    }
    /**
     *  \brief DeviceCollection = KeyedCollection<Device by ID>
     */
    using DeviceCollection =
        KeyedCollection<Device, GUID, Containers::KeyedCollectionSupport::DefaultTraits<Device, GUID, Private_::Device_Key_Extractor_>>;

    /**
     *  A rollup's history (Documentation/Design.md, "Snapshots"): the snapshots rolled into it
     */
    namespace History {
        /**
         *  One of the snapshots rolled into a rollup: the object as one observer saw it in one run, while what identifies it
         *  stayed the same. Its ID is the snapshot's; the IDs it names - a device's networks and interfaces, a network's
         *  interfaces, an interface's devices - are of their rollups, not of the snapshots it was stored with.
         */
        template <typename OBJECT>
        struct Row : OBJECT {
            GUID fObserver; ///< the WTF agent that saw it - an ID made with its database
            GUID fRun;      ///< an ID made at each start of WTF

            /**
             *  When it was seen: a device's seen ranges together, or a network's; for an interface, which has no seen of its
             *  own, the devices' it was on
             */
            optional<Range<DateTime>> fWhen;
        };
        using DeviceRow           = Row<Device>;
        using NetworkRow          = Row<Network>;
        using NetworkInterfaceRow = Row<NetworkInterface>;

        /**
         *  Maps Sequence<DeviceRow>, Sequence<NetworkRow> and Sequence<NetworkInterfaceRow>: each row as its object, with
         *  "observer", "run" and "when" beside its fields
         */
        extern const DataExchange::ObjectVariantMapper kMapper;
    }

    namespace Measurements {
        /**
         *  What a measurement series measures (Documentation/Design.md, "Measurements: the first slice"), labeled by what was
         *  seen, as a snapshot is: rollup will decide which device or network it belongs to
         */
        struct Series {
            /**
             *  What is measured, and so its unit
             */
            enum class Kind {
                eGateway,           ///< round-trip time to a network's gateway, ms
                eGatewayByLink,     ///< the same, over one of several links this host has to that network (wired and Wi-Fi), ms
                eISP,               ///< round-trip time to the ISP's first router: the first public address past the gateway, ms
                eInternet,          ///< round-trip time to a public host, through the network holding the default route, ms
                eDevice,            ///< round-trip time to a device the user watches (Device's fWatch), at an address it has now, ms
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
            friend Stroika::Foundation::Common::StroikaNaming EnumNamingRule (Kind);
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
            Set<String>               fInterfaces; ///< the network's interfaces (or the one interface read), by the IDs the OS gives them
            Set<CIDR>                 fNetworkAddresses;         ///< the network as seen: its address ranges,
            Set<InternetAddress>      fGateways;                 ///< its gateways,
            Set<String>               fGatewayHardwareAddresses; ///< and their hardware addresses
            optional<InternetAddress> fTarget;                   ///< what is probed - none for DNS lookups, and what is read from the OS
            optional<String>          fTargetHardwareAddress;    ///< for Wi-Fi, the access point's (its BSSID)
            optional<String>          fSSID;                     ///< for Wi-Fi, the network's name

            bool operator== (const Series&) const = default;
        };

        /**
         *  One day of one measurement series (MongoDB's "bucket pattern"): its intervals' values by column, the Nth of each the
         *  interval starting N intervals after midnight UTC, and missing where none was measured (the min, average... also
         *  where nothing was answered). Values are in the series' unit (Series::Kind). Its ID is a hash of its series,
         *  observer included, then the day, then the interval's length: so the same series makes the same ID on every peer,
         *  IDs sort by time, and a change of interval (Settings) starts another document.
         */
        struct Day {
            String                           fID;
            GUID                             fObserver; ///< the WTF agent that measured it
            Series                           fSeries;
            Time::Date                       fDay{Time::Date::kMin}; ///< UTC
            unsigned int                     fIntervalSeconds{};
            Sequence<optional<unsigned int>> fTried;    ///< probes sent, or samples read (every Settings' sampleSeconds)
            Sequence<optional<unsigned int>> fAnswered; ///< probes answered, or samples that gave a value
            Sequence<optional<double>>       fMin;
            Sequence<optional<double>>       fAverage;
            Sequence<optional<double>>       fMax;
            Sequence<optional<double>>       fP95;
            Sequence<optional<double>>       fJitter; ///< probed series only: the average change between successive round-trip times
        };

        /**
         *  One series' samples of the last hour - each probe's round-trip time, or each value read from the OS - by column,
         *  oldest first: the Nth taken fSeconds[N] after fStart, its value fValues[N] (missing where not answered). Kept in
         *  memory, so none from before WTF started; never stored.
         */
        struct Recent {
            Series                     fSeries;
            DateTime                   fStart{DateTime::kMin}; ///< the first sample's time, UTC
            Sequence<double>           fSeconds;               ///< each sample's time, seconds after fStart (to the millisecond)
            Sequence<optional<double>> fValues;                ///< in the series' unit (Series::Kind)
        };

        /**
         *  How a network is doing now: each hop on the way out - its gateway, the ISP's first router, the public hosts - DNS, and
         *  each device watched on it, judged from the probes of the last 15 minutes against its own usual; and where any
         *  trouble starts. Computed when asked for, never stored.
         */
        struct Health {
            enum class Status {
                eNone,   ///< not probed in the last 15 minutes
                eNormal, ///< neither slow nor losing more than a few pings
                eSlow,   ///< slower than usual, or losing some pings
                eBad,    ///< very slow, or losing many
                eDown,   ///< probed, and nothing answered
            };
            friend constexpr Stroika::Foundation::Common::EnumBounds<Status> EnumBoundsOf (Status)
            {
                return {Status::eNone, Status::eDown};
            }
            friend Stroika::Foundation::Common::StroikaNaming EnumNamingRule (Status);

            /**
             *  A hop or a watched device: the probes of its series (all of one kind; for a device, of one address) together
             */
            struct Probed {
                Series::Kind         fKind{};
                Set<InternetAddress> fTargets;     ///< what was probed
                Status               fStatus{};    ///< the worse of fRoundTripTrouble and fLossTrouble, normal if neither is there
                optional<double>     fRoundTrip;   ///< ms: the median of the probes answered
                optional<double>     fLossPercent; ///< of the probes sent

                /**
                 *  How bad its round trip is - eSlow past fSlowAbove, eBad past fBadAbove - whatever it loses; missing if it is
                 *  not slow
                 */
                optional<Status> fRoundTripTrouble;

                /**
                 *  How bad its loss is - eSlow for some of the pings lost, eBad for many - however fast it answers the others;
                 *  missing if that is few or none
                 */
                optional<Status> fLossTrouble;

                /**
                 *  ms: the round trip in the best quarter of the hours of the last two weeks: the lower quartile of the hours'
                 *  medians, from the interval averages stored - those of every series of its kind measured on the network (for a
                 *  device, probing its address), however their labels changed. So it is what it manages when all is well, even
                 *  if that is not most of the time. None with under a day of them. An event the user added can start it
                 *  afresh (Event::fLearnUsualAgain).
                 */
                optional<double> fUsual;

                /**
                 *  ms: the same, on a network's first day - from its first hour to its last, when fUsual takes over. It stands
                 *  in for fUsual, so a round trip that gets much longer that day is slow already.
                 */
                optional<double> fSoFar;

                /**
                 *  ms: the round trip past which it is slow: from fUsual, or fSoFar. Without either, fBadAbove: it is too early to
                 *  tell slow from far away.
                 */
                double fSlowAbove{};

                /**
                 *  ms: and bad: a fixed limit for its kind, whatever is usual - higher for a public host, by as much as it is
                 *  further away than the nearest one
                 */
                double fBadAbove{};
            };

            /**
             *  The gateway, the ISP's first router and the public hosts, in that order (Series::Kind's eGateway, eISP,
             *  eInternet). Each fStatus is as the hop bears on the traffic out: normal if a hop past it is, as the traffic
             *  passes through it - a router answers a probe of its own from its control plane, slowly and at a limited rate. But
             *  not one whose round trip is bad while nothing past it answers in under half that: a slow link to it, then (Wi-Fi).
             *  Of one normal for that reason, fRoundTripTrouble and fLossTrouble are missing too.
             *
             *  Then DNS (eDNS: the lookups of made-up names) - not a hop, so it says nothing of those before it, but what
             *  makes everything slow to start while each of them is normal.
             *
             *  The public hosts' fStatus is from each one's own (fPublicHosts): slow, or bad, if more than half of those answering
             *  are; down if none answers. Its fTargets are all of them, its other figures those of the hosts that make it so - the
             *  normal ones if it is normal, else the others. Its fRoundTripTrouble and fLossTrouble are the worst of theirs, but
             *  no worse than its fStatus.
             */
            Sequence<Probed> fHops;

            /**
             *  Each public host probed in the last hour, judged by itself: any one may be blocked, far away, or have troubles of
             *  its own
             */
            Sequence<Probed> fPublicHosts;

            Sequence<Probed> fWatchedDevices; ///< one for each address of a watched device probed in the last hour

            Status                 fStatus{};  ///< the status of the nearest hop not normal; normal if none is; none if no hop was probed
            optional<Series::Kind> fTroubleAt; ///< that hop: where the trouble starts
        };

        /**
         *  How a network was doing in a quarter of an hour of the past: judged as Health is, by the same usuals, but from the
         *  intervals stored, as single probes are not - so a round trip is the median of the intervals' averages. Computed
         *  when asked for, never stored.
         */
        struct PastHealth : Health {
            Range<DateTime> fWhen{}; ///< that quarter of an hour, UTC
        };

        /**
         *  Maps Day, Recent, Health, PastHealth and their Sequences - as the API returns them, and (Day) the database stores
         *  them
         */
        extern const DataExchange::ObjectVariantMapper kMapper;
    }

    /**
     *  Something that happened, which the user says may matter to how the network does - e.g. a setting of an access point
     *  changed. The UI marks it on the strips of how the network was doing, so that before it and after it can be compared.
     */
    struct Event {
        GUID           fID;
        DateTime       fWhen{DateTime::kMin}; ///< UTC
        String         fText;
        optional<GUID> fNetwork; ///< the network it is about - missing if it is about all of them

        /**
         *  What is usual (Measurements::Health::Probed::fUsual) is learned again from then on: how the network does after the
         *  event is judged only by what was measured after it - which takes a day, as when the network was new - and how it
         *  did before, by what was measured before.
         */
        bool fLearnUsualAgain{};

        static const DataExchange::ObjectVariantMapper kMapper;
    };

    /**
     *  The settings WTF keeps in its database, one document - edited through the API (PUT /api/v1/settings) and the Settings
     *  page. What WTF needs before it opens its database, or what must agree with things outside WTF (a port a reverse
     *  proxy or a container also names), is in AppSettings.json instead: InstanceSettings.
     *
     *  The defaults are what WTF does with no settings stored. A field missing from a stored document takes its default.
     */
    struct Settings {
        /**
         *  What to measure, and how often (Documentation/Design.md, "Measurements: the first slice")
         */
        struct Measurements {
            bool fGateways{true};       ///< probe each network's gateways - and over each link to it, where this host has several
            bool fISP{true};            ///< probe the ISP's first router, past the gateway of the network holding the default route
            bool fInternet{true};       ///< probe the public hosts, through the network holding the default route
            bool fDNS{true};            ///< time DNS lookups, through the OS's resolver: of made-up names, and of popular ones
            bool fWiFi{true};           ///< read each Wi-Fi interface's signal quality and link rates
            bool fTraffic{true};        ///< read each interface's bytes, errors and drops, and this host's TCP retransmits
            bool fWatchedDevices{true}; ///< probe the devices the user watches (Device's fWatch), at the addresses each has now

            /**
             *  WTF chooses three well-known public hosts - Cloudflare, Google and Quad9, or others where one of those does not
             *  answer, or is far away
             */
            bool fAutomaticPublicHosts{true};

            /**
             *  The user's own public hosts: probed too, or instead (not fAutomaticPublicHosts)
             */
            Sequence<InternetAddress> fPublicHosts;

            unsigned int fIntervalMinutes{5}; ///< a divisor of 60, so the intervals start on UTC boundaries
            unsigned int fProbesPerBurst{20};
            double       fProbeSpacingSeconds{1};
            double       fProbeTimeoutSeconds{2};
            unsigned int fSampleSeconds{10}; ///< how often Wi-Fi and traffic are read

            /**
             *  How long a burst can take: the last probe starts (fProbesPerBurst - 1) spacings after the first
             */
            nonvirtual Time::DurationSeconds GetBurstDuration () const;
        };
        Measurements fMeasurements;

        /**
         *  The first problem found, said for the user - or nullopt if these settings can be used
         */
        nonvirtual optional<String> FindProblem () const;

        static const DataExchange::ObjectVariantMapper kMapper;
    };

    /**
     *  This WTF instance's settings, as AppSettings.json gives them (and the defaults it leaves out) - read-only through the
     *  API: to change one, edit the file and restart WTF. Paths are full. And what became of the ones that can fail: listening on
     *  the ports.
     */
    struct InstanceSettings {
        filesystem::path fSettingsFile; ///< AppSettings.json
        filesystem::path fDataDirectory;
        unsigned int     fWebServerPort{};  ///< for http
        optional<String> fWebServerProblem; ///< why WTF is not answering http - missing if it is

        struct HTTPS {
            optional<unsigned int> fPort;    ///< missing only with a problem: none given, and no default
            optional<String>       fProblem; ///< why WTF is not answering https - missing if it is

            struct Certificate {
                optional<filesystem::path> fFile; ///< missing for one WTF made but could not save
                bool                       fMadeByWTF{};
                Time::DateTime             fExpires{Time::DateTime::kMin};
            };
            optional<Certificate> fCertificate;
        };
        optional<HTTPS> fHTTPS; ///< missing if turned off

        struct Database {
            enum class Kind {
                eSQLite,
                eJSONFile,
                eJSONDirectory,
            };
            friend constexpr Stroika::Foundation::Common::EnumBounds<Kind> EnumBoundsOf (Kind)
            {
                return {Kind::eSQLite, Kind::eJSONDirectory};
            }
            friend Stroika::Foundation::Common::StroikaNaming EnumNamingRule (Kind);
            friend constexpr Stroika::Foundation::Common::EnumNameText EnumeratorName (Kind e, Stroika::Foundation::Common::EnumNameText byRule)
            {
                switch (e) {
                    case Kind::eJSONFile:
                        return "JSON-File";
                    case Kind::eJSONDirectory:
                        return "JSON-Directory";
                    default:
                        return byRule;
                }
            }
            Kind             fKind{};
            filesystem::path fPath; ///< the file, or for eJSONDirectory, the directory
        };
        Database fDatabase;

        optional<filesystem::path> fBackupFile; ///< the JSON file the database is copied to, with each database update; none if not

        struct Logging {
            bool fToSystemLog{}; ///< syslog, or the Windows event log
            bool fToStdOut{};
        };
        Logging fLogging;

        static const DataExchange::ObjectVariantMapper kMapper;
    };

    /**
     */
    struct DeviceSortParameters {

        /**
         */
        struct SearchTerm {
            /**
             */
            enum class By {
                eAddress,
                ePriority,
                eName,
                eType,
            };
            friend constexpr Stroika::Foundation::Common::EnumBounds<By> EnumBoundsOf (By)
            {
                return {By::eAddress, By::eType};
            }
            friend Stroika::Foundation::Common::StroikaNaming EnumNamingRule (By);

            By             fBy{};
            optional<bool> fAscending;

            nonvirtual String ToString () const;

            static const DataExchange::ObjectVariantMapper kMapper;
        };
        Sequence<SearchTerm> fSearchTerms;

        // GUID or CIDR
        optional<String> fCompareNetwork;

        nonvirtual String ToString () const;

        static const DataExchange::ObjectVariantMapper kMapper;
    };

    namespace Operations {

        struct TraceRouteResults {
            struct Hop {
                optional<Duration> fTime;    // time to that hop - nullopt if it did not answer
                String             fAddress; // address of hop - can be InternetAddress or DNS address depending
            };
            Sequence<Hop> fHops;
        };

        struct DNSLookupResults {
            optional<String> fResult;     // just print first result - maybe missing if error occured on lookup
            Duration         fLookupTime; // often misleadingly quick due to caching
        };

        extern const DataExchange::ObjectVariantMapper kMapper;
    }

    struct About {
        Version fOverallApplicationVersion;

        struct APIServerInfo {

            Version fVersion;

            /**
             *  A Debug build: Stroika's assertions checked (qStroika_Foundation_Debug_AssertionsChecked), and usually not
             *  optimized - much slower than a Release build, so no guide to WTF's performance.
             */
            bool fDebugBuild{qStroika_Foundation_Debug_AssertionsChecked};

            struct ComponentInfo {
                String        fName;
                String        fVersion;
                optional<URI> fURL;

                nonvirtual String ToString () const;
            };
            Sequence<ComponentInfo> fComponentVersions;

            struct CurrentMachine {
                optional<GUID>     fDevice; ///< its device (GET /api/v1/devices/{id}) - none until WTF's database has loaded
                OperatingSystem    fOperatingSystem;
                optional<Duration> fMachineUptime;
                optional<double>   fTotalCPUUsage{};
                optional<double>   fRunQLength{};

                nonvirtual String ToString () const;
            };
            CurrentMachine fCurrentMachine;

            struct CurrentProcess {
                optional<Duration> fProcessUptime;
                optional<double>   fAverageCPUTimeUsed;
                optional<uint64_t> fWorkingOrResidentSetSize;
                optional<double>   fCombinedIOReadRate;
                optional<double>   fCombinedIOWriteRate;

                nonvirtual String ToString () const;
            };
            CurrentProcess fCurrentProcess;

            /**
             * WSAPI related stats - for now - averaged over the last 5 minutes.
             * 
             *      Note - some of these stats are a bit redundant, given the WebServer
             *      ConnectionStatistics; could lose them, but maybe useful anyhow.
             */
            struct APIEndpoint {
                unsigned int               fCallsCompleted{};
                CommonStatistics<Duration> fCallTimes;
                unsigned int               fErrors{};
                optional<float>            fMedianRunningAPITasks;

                nonvirtual String ToString () const;
            };
            optional<APIEndpoint> fAPIEndpoint;

            /**
              * Statistics from the WebServer (@todo TBD timing interval for interpretation)
              *     also should add much more in the way of stats! Like backlog, endpoints, etc... Number of alive connections; Number of new connections in last N seconds;
              */
            struct WebServer {
                struct ThreadPool {
                    unsigned int       fThreads{};
                    unsigned int       fTasksStillQueued{};
                    optional<Duration> fAverageTaskRunTime;
                };
                ThreadPool fThreadPool;

                struct ConnectionStatistics {
                    size_t                     fNumberOfOpenConnections{};
                    size_t                     fNumberOfActiveConnections{};
                    CommonStatistics<Duration> fDurationOfOpenConnections;
                    CommonStatistics<Duration> fDurationOfOpenConnectionsRequests;
                    CommonStatistics<Duration> fDurationOfActiveConnectionsRequests;
                    size_t                     fConnectionsPiningForTheFjords{};
                };
                ConnectionStatistics fConnections;

                nonvirtual String ToString () const;
            };
            optional<WebServer> fWebServer;

            /**
             * Database related stats - for now - averaged over the last 5 minutes.
             */
            struct Database {
                unsigned int               fReads{};
                unsigned int               fWrites{};
                unsigned int               fErrors{};
                CommonStatistics<Duration> fReadDurationStats;
                CommonStatistics<Duration> fWriteDurationStats;
                optional<uintmax_t>        fFileSize;

                nonvirtual String ToString () const;
            };
            optional<Database> fDatabase;

            nonvirtual String ToString () const;
        };
        APIServerInfo          fAPIServerInfo;
        optional<HealthStatus> fHealthStatus;

        nonvirtual String ToString () const;

        static const DataExchange::ObjectVariantMapper kMapper;
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Model.inl"

#endif /*_WhyTheFuckIsMyNetworkSoSlow_BackendApp_WebServices_Model_h_*/
