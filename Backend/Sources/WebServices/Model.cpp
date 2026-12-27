/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/Cryptography/Digest/Algorithm/MD5.h"
#include "Stroika/Foundation/Cryptography/Digest/Digester.h"
#include "Stroika/Foundation/DataExchange/Variant/JSON/Writer.h"
#include "Stroika/Foundation/IO/Network/CIDR.h"
#include "Stroika/Foundation/IO/Network/InternetAddress.h"
#include "Stroika/Foundation/Memory/Optional.h"

#include "Stroika/Frameworks/UPnP/SSDP/Advertisement.h"

#include "Model.h"

using namespace std;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::IO::Network;

using Memory::NullCoalesce;
using Stroika::Foundation::Common::GUID;
using Traversal::Range;

using namespace WhyTheFuckIsMyNetworkSoSlow;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model;

namespace {
    // lower-camel-case names happier in javascript? Its openness written only where not fully closed (none are)
    const ObjectVariantMapper::TypeMappingDetails kDateRangeMapper_ =
        ObjectVariantMapper::MakeCommonSerializer<Range<DateTime>> (ObjectVariantMapper::RangeSerializerOptions{
            .fLowerBoundFieldName = "lowerBound"sv, .fUpperBoundFieldName = "upperBound"sv, .fDefaultOpenness = Traversal::RangeOpenness::eFullyClosed});

    const ObjectVariantMapper::TypeMappingDetails kOptionalDateRangeMapper_ =
        ObjectVariantMapper::MakeCommonSerializer<optional<Range<DateTime>>> (ObjectVariantMapper::OptionalSerializerOptions{kDateRangeMapper_});
}

namespace {
    void MergeSeen_ (Range<DateTime>* target2Update, const Range<DateTime>& timeToInclude)
    {
        RequireNotNull (target2Update);
        *target2Update = target2Update->UnionBounds (timeToInclude);
    }
    void MergeSeen_ (Device::SeenType* lhs, const Device::SeenType& rhs)
    {
        RequireNotNull (lhs);
        // @todo consider if this should be a disjoint union and use Range::Union.... - more logically correct, but perhaps less useful
        if (rhs.fARP) {
            lhs->fARP = NullCoalesce (lhs->fARP).UnionBounds (*rhs.fARP);
        }
        if (rhs.fCollector) {
            lhs->fCollector = NullCoalesce (lhs->fCollector).UnionBounds (*rhs.fCollector);
        }
        if (rhs.fICMP) {
            lhs->fICMP = NullCoalesce (lhs->fICMP).UnionBounds (*rhs.fICMP);
        }
        if (rhs.fTCP) {
            lhs->fTCP = NullCoalesce (lhs->fTCP).UnionBounds (*rhs.fTCP);
        }
        if (rhs.fUDP) {
            lhs->fUDP = NullCoalesce (lhs->fUDP).UnionBounds (*rhs.fUDP);
        }
    };
}

/*
 ********************************************************************************
 ******************************** Model::HealthStatus ***************************
 ********************************************************************************
 */
String HealthStatus::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "ok: "sv << fOK;
    if (fWarnings) {
        sb << ", warnings: "sv << fWarnings;
    }
    sb << "}"sv;
    return sb;
}

const ObjectVariantMapper HealthStatus::kMapper = [] () {
    ObjectVariantMapper mapper;
    mapper.AddCommonType<Sequence<String>> ();
    mapper.AddCommonType<optional<Sequence<String>>> ();
    mapper.AddClass<HealthStatus> ({
        {"ok"sv, &HealthStatus::fOK},
        {"warnings"sv, &HealthStatus::fWarnings},
    });
    return mapper;
}();

/*
 ********************************************************************************
 ************************** Model::OperatingSystem ******************************
 ********************************************************************************
 */
String OperatingSystem::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "majorOSCategory: "sv << fMajorOSCategory;
    sb << ", fullVersionedOSName: "sv << fFullVersionedOSName;
    sb << "}"sv;
    return sb;
}

const ObjectVariantMapper OperatingSystem::kMapper = [] () {
    ObjectVariantMapper mapper;
    mapper.AddClass<OperatingSystem> ({
        {"majorOSCategory"sv, &OperatingSystem::fMajorOSCategory},
        {"fullVersionedName"sv, &OperatingSystem::fFullVersionedOSName},
    });
    return mapper;
}();

/*
 ********************************************************************************
 ***************************** Model::Manufacturer ******************************
 ********************************************************************************
 */
String Model::Manufacturer::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "shortName: "sv << fShortName << ", "sv;
    sb << "fullName: "sv << fFullName << ", "sv;
    sb << "webSiteURL: "sv << fWebSiteURL;
    sb << "}"sv;
    return sb;
}

const ObjectVariantMapper Model::Manufacturer::kMapper = [] () {
    ObjectVariantMapper mapper;
    mapper.AddCommonType<optional<String>> ();
    mapper.AddCommonType<URI> ();
    mapper.AddCommonType<optional<URI>> ();
    mapper.AddClass<Manufacturer> ({
        {"shortName"sv, &Manufacturer::fShortName},
        {"fullName"sv, &Manufacturer::fFullName},
        {"webSiteURL"sv, &Manufacturer::fWebSiteURL},
    });
    return mapper;
}();

/*
 ********************************************************************************
 **************************** Model::NetworkInterface ***************************
 ********************************************************************************
 */
String NetworkInterface::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "ID: "sv << fID << ", ";
    sb << "Internal-Interface-ID: "sv << fInternalInterfaceID << ", "sv;
    sb << "Friendly-Name: "sv << fFriendlyName << ", "sv;
    if (fDescription) {
        sb << "Description: "sv << *fDescription << ", "sv;
    }
    if (fType) {
        sb << "Type: "sv << *fType << ", "sv;
    }
    if (fHostInternal) {
        sb << "Host-Internal: "sv << *fHostInternal << ", "sv;
    }
    if (fHardwareAddress) {
        sb << "Hardware-Address: "sv << *fHardwareAddress << ", "sv;
    }
    if (fTransmitSpeedBaud) {
        sb << "Transmit-Speed-Baud: "sv << *fTransmitSpeedBaud << ", "sv;
    }
    if (fReceiveLinkSpeedBaud) {
        sb << "Receive-Link-Speed-Baud: "sv << *fReceiveLinkSpeedBaud << ", "sv;
    }
    if (fWirelessInfo) {
        sb << "Wireless-Info: "sv << fWirelessInfo << ", "sv;
    }
    sb << "Bindings: "sv << fBindings << ", "sv;

    sb << "Gateways: "sv << fGateways << ", "sv;
    sb << "DNS-Servers: "sv << fDNSServers << ", "sv;
    if (fStatus) {
        sb << "Status: "sv << *fStatus << ", "sv;
    }
    if (fAttachedToDevices) {
        sb << "AttachedToDevices: "sv << *fAttachedToDevices << ", "sv;
    }
    if (fAggregatesReversibly) {
        sb << "AggregatesReversibly: "sv << fAggregatesReversibly << ", "sv;
    }
    if (fAggregatesIrreversibly) {
        sb << "AggregatesIrreversibly: "sv << fAggregatesIrreversibly;
    }
    sb << "}"sv;
    return sb;
}

namespace {
    /*
     *  ENUM_TYPE's names, as ObjectVariantMapper writes them - and read, besides, as Stroika v3.0d25 named it: the records
     *  stored before WTF moved to Stroika v3.0d26 hold those names (its upgrade notes, "Enumerations and names"). Most
     *  lost only their hyphens ("Not-Ready" is "NotReady"); otherOldNames gives those that changed otherwise.
     */
    template <typename ENUM_TYPE>
    ObjectVariantMapper::TypeMappingDetails NamesReadingStroikaV3d25s_ (const Mapping<String, ENUM_TYPE>& otherOldNames = {})
    {
        ObjectVariantMapper::TypeMappingDetails current = ObjectVariantMapper::MakeCommonSerializer_NamedEnumerations<ENUM_TYPE> ();
        ObjectVariantMapper::ToObjectMapperType<ENUM_TYPE> readCurrent = current.ToObjectMapper<ENUM_TYPE> ();
        return ObjectVariantMapper::TypeMappingDetails{
            current.FromObjectMapper<ENUM_TYPE> (),
            ObjectVariantMapper::ToObjectMapperType<ENUM_TYPE>{
                [readCurrent, otherOldNames] (const ObjectVariantMapper& mapper, const VariantValue& d, ENUM_TYPE* intoObj) -> void {
                    String name = d.As<String> ();
                    if (Stroika::Foundation::Common::kDefaultNames<ENUM_TYPE>.PeekValue (name.As<wstring> ())) {
                        readCurrent (mapper, d, intoObj);
                    }
                    else if (optional<ENUM_TYPE> e = otherOldNames.Lookup (name)) {
                        *intoObj = *e;
                    }
                    else {
                        readCurrent (mapper, VariantValue{name.ReplaceAll (String{"-"sv}, String{})}, intoObj);
                    }
                }}};
    }

    // Stroika v3.0d25's name for a host-internal interface's type, before Interface::fHostInternal said it
    constexpr auto kV3d25HostInternalTypeName_ = "Device-Virtual-Internal-Network"sv;
}

const ObjectVariantMapper NetworkInterface::kMapper = [] () {
    ObjectVariantMapper mapper;

    using InterfaceType = NetworkInterface::Type;
    mapper.Add (NamesReadingStroikaV3d25s_<InterfaceType> ({
        {"Wired-Ethernet"sv, InterfaceType::eEthernet},
        {"WIFI"sv, InterfaceType::eWiFi},
        {String{kV3d25HostInternalTypeName_}, InterfaceType::eEthernet}, // and fHostInternal (fAfterTo, below)
    }));
    mapper.AddCommonType<optional<NetworkInterface::Type>> ();
    mapper.AddCommonType<optional<bool>> ();
    mapper.AddCommonType<InternetAddress> ();
    mapper.AddCommonType<optional<InternetAddress>> ();
    mapper.AddCommonType<Sequence<InternetAddress>> ();
    mapper.AddCommonType<optional<Sequence<InternetAddress>>> ();

    using IO::Network::CIDR;
    mapper.AddCommonType<CIDR> ();
    mapper.AddCommonType<Set<CIDR>> ();
    mapper.AddCommonType<Collection<CIDR>> ();
    mapper.AddCommonType<Collection<InternetAddress>> ();

    mapper.Add (NamesReadingStroikaV3d25s_<IO::Network::Interface::WirelessInfo::State> ());
    mapper.AddCommonType<optional<IO::Network::Interface::WirelessInfo::State>> ();
    mapper.Add (NamesReadingStroikaV3d25s_<IO::Network::Interface::WirelessInfo::ConnectionMode> (
        {{"Discover-Secrure"sv, IO::Network::Interface::WirelessInfo::ConnectionMode::eDiscoverSecure}}));
    mapper.AddCommonType<optional<IO::Network::Interface::WirelessInfo::ConnectionMode>> ();
    mapper.AddCommonType<IO::Network::Interface::WirelessInfo::BSSType> ();
    mapper.AddCommonType<optional<IO::Network::Interface::WirelessInfo::BSSType>> ();
    mapper.AddCommonType<IO::Network::Interface::WirelessInfo::PhysicalConnectionType> ();
    mapper.AddCommonType<optional<IO::Network::Interface::WirelessInfo::PhysicalConnectionType>> ();
    mapper.Add (NamesReadingStroikaV3d25s_<IO::Network::Interface::WirelessInfo::AuthAlgorithm> ());
    mapper.AddCommonType<optional<IO::Network::Interface::WirelessInfo::AuthAlgorithm>> ();

    mapper.AddClass<NetworkInterface::WirelessInfo> ({
        {"SSID"sv, &NetworkInterface::WirelessInfo::fSSID},
        {"state"sv, &NetworkInterface::WirelessInfo::fState},
        {"connectionMode"sv, &NetworkInterface::WirelessInfo::fConnectionMode},
        {"profileName"sv, &NetworkInterface::WirelessInfo::fProfileName},
        {"BSSType"sv, &NetworkInterface::WirelessInfo::fBSSType},
        {"MACAddress"sv, &NetworkInterface::WirelessInfo::fMACAddress},
        {"physicalConnectionType"sv, &NetworkInterface::WirelessInfo::fPhysicalConnectionType},
        {"signalQuality"sv, &NetworkInterface::WirelessInfo::fSignalQuality},
        {"securityEnabled"sv, &NetworkInterface::WirelessInfo::fSecurityEnabled},
        {"802.1XEnabled"sv, &NetworkInterface::WirelessInfo::f8021XEnabled},
        {"authAlgorithm"sv, &NetworkInterface::WirelessInfo::fAuthAlgorithm},
        {"cipher"sv, &NetworkInterface::WirelessInfo::fCipher},
    });
    mapper.AddCommonType<optional<NetworkInterface::WirelessInfo>> ();
    mapper.AddCommonType<NetworkInterface::Status> ();
    mapper.AddCommonType<Set<NetworkInterface::Status>> ();
    mapper.AddCommonType<optional<Set<NetworkInterface::Status>>> ();

    mapper.AddCommonType<optional<GUID>> ();
    mapper.AddCommonType<Set<GUID>> ();
    mapper.AddCommonType<optional<Set<GUID>>> ();

    // fBindings is two keys, boundAddressRanges and boundAddresses - each present only when not empty - mapped in fAfterFrom
    // and fAfterTo: a StructFieldInfo names a member of the class, not a member of one (fBindings.fAddressRanges), and two
    // StructFieldInfos for the one fBindings fail Stroika's duplicate-field check (a WeakAssert)
    mapper.AddClass<NetworkInterface> (
        {
            {"platformInterfaceID"sv, &NetworkInterface::fInternalInterfaceID},
            {"id"sv, &NetworkInterface::fID},
            {"attachedToDevices"sv, &NetworkInterface::fAttachedToDevices},
            {"friendlyName"sv, &NetworkInterface::fFriendlyName},
            {"description"sv, &NetworkInterface::fDescription},
            {"type"sv, &NetworkInterface::fType},
            {"hostInternal"sv, &NetworkInterface::fHostInternal},
            {"hardwareAddress"sv, &NetworkInterface::fHardwareAddress},
            {"transmitSpeedBaud"sv, &NetworkInterface::fTransmitSpeedBaud},
            {"receiveLinkSpeedBaud"sv, &NetworkInterface::fReceiveLinkSpeedBaud},
            {"wirelessInformation"sv, &NetworkInterface::fWirelessInfo},
            {"gateways"sv, &NetworkInterface::fGateways},
            {"DNSServers"sv, &NetworkInterface::fDNSServers},
            {"status"sv, &NetworkInterface::fStatus},
            {"aggregatesReversibly"sv, &NetworkInterface::fAggregatesReversibly},
            {"aggregatesIrreversibly"sv, &NetworkInterface::fAggregatesIrreversibly},
#if qStroika_Foundation_Debug_AssertionsChecked
            {"debugProps"sv, &NetworkInterface::fDebugProps},
#endif
        },
        {.fAfterFrom = [] (const ObjectVariantMapper& mapper, const NetworkInterface* objOfType, VariantValue* updateResult) -> void {
             Mapping<String, VariantValue> m = updateResult->As<Mapping<String, VariantValue>> ();
             if (not objOfType->fBindings.fAddressRanges.empty ()) {
                 m.Add ("boundAddressRanges"sv, mapper.FromObject (objOfType->fBindings.fAddressRanges));
             }
             if (not objOfType->fBindings.fAddresses.empty ()) {
                 m.Add ("boundAddresses"sv, mapper.FromObject (objOfType->fBindings.fAddresses));
             }
             *updateResult = VariantValue{m};
         },
         .fAfterTo = [] (const ObjectVariantMapper& mapper, const VariantValue& d, NetworkInterface* intoObj) -> void {
             Mapping<String, VariantValue> m = d.As<Mapping<String, VariantValue>> ();
             if (not intoObj->fHostInternal and m.Lookup ("type"sv) == VariantValue{String{kV3d25HostInternalTypeName_}}) {
                 intoObj->fHostInternal = true;
             }
             if (optional<VariantValue> o = m.Lookup ("boundAddressRanges"sv); o and *o != VariantValue{}) {
                 intoObj->fBindings.fAddressRanges = mapper.ToObject<Collection<CIDR>> (*o);
             }
             if (optional<VariantValue> o = m.Lookup ("boundAddresses"sv); o and *o != VariantValue{}) {
                 intoObj->fBindings.fAddresses = mapper.ToObject<Collection<InternetAddress>> (*o);
             }
         }});

    mapper.AddCommonType<Collection<NetworkInterface>> ();
    return mapper;
}();

NetworkInterface NetworkInterface::Rollup (const optional<NetworkInterface>& previousRollupNetworkInterface, const NetworkInterface& instanceNetwork2Add)
{
    NetworkInterface r     = previousRollupNetworkInterface.value_or (NetworkInterface{});
    r.fInternalInterfaceID = instanceNetwork2Add.fInternalInterfaceID;
    if (not instanceNetwork2Add.fFriendlyName.empty ()) {
        r.fFriendlyName = instanceNetwork2Add.fFriendlyName;
    }
    Memory::CopyToIf (&r.fDescription, instanceNetwork2Add.fDescription);
    Memory::CopyToIf (&r.fType, instanceNetwork2Add.fType);
    Memory::CopyToIf (&r.fHostInternal, instanceNetwork2Add.fHostInternal);
    Memory::CopyToIf (&r.fHardwareAddress, instanceNetwork2Add.fHardwareAddress);
    if (r.fAggregatesReversibly) {
        r.fAggregatesReversibly->Add (instanceNetwork2Add.fID);
    }
    else {
        r.fAggregatesReversibly = Set<GUID>{instanceNetwork2Add.fID};
    }
    return r;
}

/*
 ********************************************************************************
 ********************** Model::Network::UserOverridesType ***********************
 ********************************************************************************
 */
bool Model::Network::UserOverridesType::IsNonTrivial () const
{
    return fName or fTags or fNotes or fAggregateNetworks or fAggregateGatewayHardwareAddresses or fAggregateNetworkInterfaces;
}

String Model::Network::UserOverridesType::ToString () const
{
    StringBuilder sb;
    sb << "{";
    if (fName) {
        sb << "Name: "sv << fName << ", "sv;
    }
    if (fTags) {
        sb << "Tags: "sv << fTags << ", "sv;
    }
    if (fNotes) {
        sb << "Notes: "sv << fNotes << ", "sv;
    }
    if (fAggregateNetworks) {
        sb << "AggregateNetworks: "sv << fAggregateNetworks << ", "sv;
    }
    if (fAggregateGatewayHardwareAddresses) {
        sb << "AggregateGatewayHardwareAddresses: "sv << fAggregateGatewayHardwareAddresses << ", "sv;
    }
    if (fAggregateNetworkInterfaces) {
        sb << "AggregateNetworkInterfaces: "sv << fAggregateNetworkInterfaces;
    }
    sb << "}"sv;
    return sb;
}

const DataExchange::ObjectVariantMapper Model::Network::UserOverridesType::kMapper = [] () {
    ObjectVariantMapper mapper;
    mapper.AddCommonType<optional<String>> ();
    mapper.AddCommonType<Set<String>> ();
    mapper.AddCommonType<optional<Set<String>>> ();
    mapper.AddCommonType<Set<GUID>> ();
    mapper.AddCommonType<optional<Set<GUID>>> ();
    mapper.AddClass<UserOverridesType> ({
        {"name"sv, &UserOverridesType::fName},
        {"tags"sv, &UserOverridesType::fTags},
        {"notes"sv, &UserOverridesType::fNotes},
        {"aggregateNetworks"sv, &UserOverridesType::fAggregateNetworks},
        {"aggregateGatewayHardwareAddresses"sv, &UserOverridesType::fAggregateGatewayHardwareAddresses},
        {"aggregateNetworkInterfaces"sv, &UserOverridesType::fAggregateNetworkInterfaces},
    });
    return mapper;
}();

/*
 ********************************************************************************
 ********************************** Model::Network ******************************
 ********************************************************************************
 */
Network Network::Merge (const Network& baseNetwork, const Network& priorityNetwork)
{
    // Note: items that are atomic can be copied with CopyToIf (handles optional part)
    // Items that are structured, if (most of the time) you want to just conditionally replace the ones
    // that are present, iterate and copy2if or add subelements.
    Network merged = baseNetwork;
    merged.fID     = priorityNetwork.fID;
    for (const auto& i : priorityNetwork.fNames) {
        merged.fNames.Add (i.fName, i.fPriority);
    }
    merged.fNetworkAddresses.AddAll (priorityNetwork.fNetworkAddresses);
    merged.fAttachedInterfaces.AddAll (priorityNetwork.fAttachedInterfaces);
    merged.fGateways += priorityNetwork.fGateways;
    merged.fGatewayHardwareAddresses += priorityNetwork.fGatewayHardwareAddresses;
    priorityNetwork.fDNSServers.Apply ([&] (auto inetAddr) { merged.fDNSServers += inetAddr; });
    Memory::AccumulateIf (&merged.fExternalAddresses, priorityNetwork.fExternalAddresses);
    Memory::CopyToIf (&merged.fGEOLocInformation, priorityNetwork.fGEOLocInformation);
    Memory::CopyToIf (&merged.fInternetServiceProvider, priorityNetwork.fInternetServiceProvider);
    MergeSeen_ (&merged.fSeen, priorityNetwork.fSeen);
    Memory::AccumulateIf (&merged.fAggregatesReversibly, priorityNetwork.fAggregatesReversibly); // @todo consider if this is right way to combine
    Memory::AccumulateIf (&merged.fAggregatesIrreversibly, priorityNetwork.fAggregatesIrreversibly);
    Memory::CopyToIf (&merged.fUserOverrides, priorityNetwork.fUserOverrides); // for now, no need to look inside and accumulate because only one place can generate user-overrides - some special TBD database record - LGP 2022-09-14
#if qStroika_Foundation_Debug_AssertionsChecked
    if (priorityNetwork.fDebugProps) {
        // copy sub-elements of debug props
        Mapping<String, VariantValue> newProps = NullCoalesce (merged.fDebugProps);
        for (auto i : *priorityNetwork.fDebugProps) {
            newProps.Add (i);
        }
        merged.fDebugProps = newProps;
    }
#endif
    return merged;
}

Network Network::Rollup (const Network& rollupNetwork, const Network& instanceNetwork2Add)
{
    // @todo this must take ARG OF attachedNetworkInterfaceDicoveryID2RollupIDMap and use for merged in interfaces (not just savedInterfaces)

    // Use seen.Ever() to decide which 'device' gets precedence in merging. Give the most
    // recent device precedence
    Network merged = (rollupNetwork.fSeen.empty () or rollupNetwork.fSeen.GetUpperBound () < instanceNetwork2Add.fSeen.GetUpperBound ())
                         ? Merge (rollupNetwork, instanceNetwork2Add)
                         : Merge (instanceNetwork2Add, rollupNetwork);
    // regardless of dates, keep the rollupDevice GUID and original rolled up interface ids
    merged.fID                     = rollupNetwork.fID;
    merged.fAttachedInterfaces     = rollupNetwork.fAttachedInterfaces;
    merged.fAggregatesReversibly   = rollupNetwork.fAggregatesReversibly;
    merged.fAggregatesIrreversibly = rollupNetwork.fAggregatesIrreversibly;

    if (merged.fAggregatesReversibly.has_value ()) {
        merged.fAggregatesReversibly->Add (instanceNetwork2Add.fID);
    }
    else {
        merged.fAggregatesReversibly = Set<GUID>{instanceNetwork2Add.fID};
    }
    // merged.fAggregatesIrreversibly = nullopt;
    Memory::CopyToIf (&merged.fUserOverrides, instanceNetwork2Add.fUserOverrides); // for now, no need to look inside and accumulate because only one place can generate user-overrides - some special TBD database record - LGP 2022-09-14
    return merged;
}

String Network::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "ID: "sv << fID << ", "sv;
    sb << "Network-Addresses: "sv << fNetworkAddresses << ", "sv;
    sb << "Names: "sv << fNames << ", ";
    sb << "Attached-Interfaces: "sv << fAttachedInterfaces << ", "sv;
    sb << "Gateways: " << fGateways << ", ";
    sb << "GatewayHardwareAddresses: "sv << fGatewayHardwareAddresses << ", "sv;
    sb << "DNS-Servers: "sv << fDNSServers << ", "sv;
    sb << "Seen: "sv << fSeen << ", "sv;
    sb << "Aggregates-Reversibly: "sv << fAggregatesReversibly << ", "sv;
    sb << "Aggregates-Irreverisbly: "sv << fAggregatesIrreversibly;
    if (fIdentifiedBy) {
        sb << ", IdentifiedBy: "sv << Characters::ToString (*fIdentifiedBy);
    }
    sb << "}"sv;
    return sb;
}

const ObjectVariantMapper Network::kMapper = [] () {
    using namespace BackendApp::Common;

    ObjectVariantMapper mapper;

    using IO::Network::CIDR;
    mapper.AddCommonType<CIDR> ();
    mapper.AddCommonType<Sequence<CIDR>> ();
    mapper.AddCommonType<Set<CIDR>> ();
    mapper.AddCommonType<InternetAddress> ();
    mapper.AddCommonType<Sequence<InternetAddress>> ();
    mapper.AddCommonType<Set<InternetAddress>> ();
    mapper.AddCommonType<optional<InternetAddress>> ();
    mapper.AddCommonType<optional<Sequence<InternetAddress>>> ();
    mapper.AddCommonType<optional<Set<InternetAddress>>> ();
    mapper.AddCommonType<optional<GUID>> ();
    mapper.AddCommonType<Set<GUID>> ();
    mapper.AddCommonType<optional<Set<GUID>>> ();
    mapper += Common::PrioritizedNames::kMapper;

    if (true) {
        // looks better as an object, than as an array
        // see https://stroika.atlassian.net/browse/STK-923
        struct laglon_ {
            float lat;
            float lon;
        };
        mapper.AddClass<laglon_> ({
            {"latitude"sv, &laglon_::lat},
            {"longitude"sv, &laglon_::lon},
        });
        mapper.Add<tuple<float, float>> (
            [] (const ObjectVariantMapper& mapper, const tuple<float, float>* obj) -> VariantValue {
                return mapper.FromObject (laglon_{get<0> (*obj), get<1> (*obj)});
            },
            [] (const ObjectVariantMapper& mapper, const VariantValue& d, tuple<float, float>* intoObj) -> void {
                auto tmp{mapper.ToObject<laglon_> (d)};
                *intoObj = make_tuple (tmp.lat, tmp.lon);
            });
    }
    else {
        mapper.AddCommonType<tuple<float, float>> (); // works but represents as an array
    }

    mapper.AddCommonType<optional<tuple<float, float>>> ();

    mapper.AddClass<InternetServiceProvider> ({
        {"name", &InternetServiceProvider::name},
    });
    mapper.AddCommonType<optional<InternetServiceProvider>> ();

    mapper.AddClass<GEOLocationInformation> ({
        {"countryCode"sv, &GEOLocationInformation::fCountryCode},
        {"city"sv, &GEOLocationInformation::fCity},
        {"regionCode"sv, &GEOLocationInformation::fRegionCode},
        {"postalCode"sv, &GEOLocationInformation::fPostalCode},
        {"coordinates"sv, &GEOLocationInformation::fLatitudeAndLongitude},
    });
    mapper.AddCommonType<optional<GEOLocationInformation>> ();

    mapper += UserOverridesType::kMapper;
    mapper.AddCommonType<optional<UserOverridesType>> ();

    mapper.AddCommonType<IdentifiedBy> ();
    mapper.AddCommonType<optional<IdentifiedBy>> ();

    mapper.AddClass<Network> ({
        {"id"sv, &Network::fID},
        {"names"sv, &Network::fNames},
        {"networkAddresses"sv, &Network::fNetworkAddresses},
        {"attachedInterfaces"sv, &Network::fAttachedInterfaces},
        {"gateways"sv, &Network::fGateways},
        {"gatewayHardwareAddresses"sv, &Network::fGatewayHardwareAddresses},
        {"DNSServers"sv, &Network::fDNSServers},
        {"externalAddresses"sv, &Network::fExternalAddresses},
        {"geographicLocation"sv, &Network::fGEOLocInformation},
        {"internetServiceProvider"sv, &Network::fInternetServiceProvider},
        {"seen"sv, &Network::fSeen, kDateRangeMapper_},
        {"aggregatesReversibly"sv, &Network::fAggregatesReversibly},
        {"aggregatesIrreversibly"sv, &Network::fAggregatesIrreversibly},
        {"identifiedBy"sv, &Network::fIdentifiedBy},
        {"userOverrides"sv, &Network::fUserOverrides},
    });
#if qStroika_Foundation_Debug_AssertionsChecked
    mapper.AddSubClass<Network, Network> ({
        {"debugProps"sv, &Network::fDebugProps},
    });
#endif
    mapper.AddCommonType<Sequence<Network>> ();

    return mapper;
}();

/*
 ********************************************************************************
 *********************** Model::NetworkAttachmentInfo ***************************
 ********************************************************************************
 */
String NetworkAttachmentInfo::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "hardwareAddresses: "sv << hardwareAddresses << ", "sv;
    sb << "localAddresses: "sv << localAddresses;
    sb << "}"sv;
    return sb;
}

/*
 ********************************************************************************
 ***************************** Model::Device::SeenType **************************
 ********************************************************************************
 */
optional<Range<DateTime>> Model::Device::SeenType::EverSeen () const
{
    optional<Range<DateTime>> result{fARP};
    if (fCollector) {
        if (result) {
            result = result->UnionBounds (*fCollector);
        }
        else {
            result = fCollector;
        }
    }
    if (fICMP) {
        if (result) {
            result = result->UnionBounds (*fICMP);
        }
        else {
            result = fICMP;
        }
    }
    if (fTCP) {
        if (result) {
            result = result->UnionBounds (*fTCP);
        }
        else {
            result = fTCP;
        }
    }
    if (fUDP) {
        if (result) {
            result = result->UnionBounds (*fUDP);
        }
        else {
            result = fUDP;
        }
    }
    return result;
}

String Model::Device::SeenType::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "ARP: "sv << fARP << ", "sv;
    sb << "Collector: "sv << fCollector << ", "sv;
    sb << "ICMP: " << fICMP << ", "sv;
    sb << "TCP: "sv << fTCP << ", "sv;
    sb << "UDP: "sv << fUDP;
    sb << "}"sv;
    return sb;
}

const DataExchange::ObjectVariantMapper Model::Device::SeenType::kMapper = [] () {
    ObjectVariantMapper mapper;
    mapper.AddCommonType<Traversal::Range<DateTime>> ();
    mapper.AddClass<SeenType> ({
        {"ARP"sv, &SeenType::fARP, kOptionalDateRangeMapper_},
        {"Collector"sv, &SeenType::fCollector, kOptionalDateRangeMapper_},
        {"ICMP"sv, &SeenType::fICMP, kOptionalDateRangeMapper_},
        {"UDP"sv, &SeenType::fUDP, kOptionalDateRangeMapper_},
        {"TCP"sv, &SeenType::fTCP, kOptionalDateRangeMapper_},
    });
    return mapper;
}();

/*
 ********************************************************************************
 ********************** Model::Device::UserOverridesType ************************
 ********************************************************************************
 */
bool Model::Device::UserOverridesType::IsNonTrivial () const
{
    return fName or fTags or fNotes or fWatch or fConnection or fAggregateDevices or fAggregateDeviceHardwareAddresses;
}

String Model::Device::UserOverridesType::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    if (fName) {
        sb << "Name: "sv << fName << ", "sv;
    }
    if (fTags) {
        sb << "Tags: "sv << fTags << ", "sv;
    }
    if (fNotes) {
        sb << "Notes: "sv << fNotes << ", "sv;
    }
    if (fWatch) {
        sb << "Watch: "sv << fWatch << ", "sv;
    }
    if (fConnection) {
        sb << "Connection: "sv << fConnection << ", "sv;
    }
    if (fAggregateDevices) {
        sb << "AggregateDevices: "sv << fAggregateDevices << ", "sv;
    }
    if (fAggregateDeviceHardwareAddresses) {
        sb << "AggregateDeviceHardwareAddresses: "sv << fAggregateDeviceHardwareAddresses << ", "sv;
    }
    sb << "}"sv;
    return sb;
}

const DataExchange::ObjectVariantMapper Model::Device::UserOverridesType::kMapper = [] () {
    ObjectVariantMapper mapper;
    mapper.AddCommonType<optional<String>> ();
    mapper.AddCommonType<Set<String>> ();
    mapper.AddCommonType<optional<Set<String>>> ();
    mapper.AddCommonType<Set<GUID>> ();
    mapper.AddCommonType<optional<Set<GUID>>> ();
    mapper.AddCommonType<optional<bool>> ();
    mapper.AddCommonType<Connection> ();
    mapper.AddCommonType<optional<Connection>> ();
    mapper.AddClass<UserOverridesType> ({
        {"name"sv, &UserOverridesType::fName},
        {"tags"sv, &UserOverridesType::fTags},
        {"notes"sv, &UserOverridesType::fNotes},
        {"watch"sv, &UserOverridesType::fWatch},
        {"connection"sv, &UserOverridesType::fConnection},
        {"aggregateDevices"sv, &UserOverridesType::fAggregateDevices},
        {"aggregateDeviceHardwareAddresses"sv, &UserOverridesType::fAggregateDeviceHardwareAddresses},
    });
    return mapper;
}();

/*
 ********************************************************************************
 ************************** Model::Device::PingsType ****************************
 ********************************************************************************
 */
const DataExchange::ObjectVariantMapper Model::Device::PingsType::kMapper = [] () {
    ObjectVariantMapper mapper;
    mapper.AddCommonType<optional<double>> ();
    mapper.AddClass<PingsType> ({
        {"sent"sv, &PingsType::fSent},
        {"answered"sv, &PingsType::fAnswered},
        {"min"sv, &PingsType::fMin},
        {"p90"sv, &PingsType::fP90},
    });
    return mapper;
}();

/*
 ********************************************************************************
 ********************************* Model::Device ********************************
 ********************************************************************************
 */
namespace {
    // The later pings, once there are enough of them to tell something; till then, those with more answers
    void MergePings_ (optional<Mapping<InternetAddress, Device::PingsType>>* merged, const optional<Mapping<InternetAddress, Device::PingsType>>& later)
    {
        constexpr unsigned int kEnough_ = 5;
        if (not later) {
            return;
        }
        Mapping<InternetAddress, Device::PingsType> result = NullCoalesce (*merged);
        for (const auto& [address, pings] : *later) {
            if (optional<Device::PingsType> before = result.Lookup (address);
                not before or pings.fAnswered >= kEnough_ or pings.fAnswered >= before->fAnswered) {
                result.Add (address, pings);
            }
        }
        *merged = result;
    }
}

const ObjectVariantMapper Device::kMapper = [] () {
    ObjectVariantMapper mapper;

    mapper += OperatingSystem::kMapper;
    mapper.AddCommonType<optional<OperatingSystem>> ();
    mapper += Manufacturer::kMapper;
    mapper.AddCommonType<optional<Manufacturer>> ();
    mapper.AddCommonType<InternetAddress> ();
    mapper.AddCommonType<optional<InternetAddress>> ();
    mapper.AddCommonType<Sequence<InternetAddress>> ();
    mapper.AddCommonType<CIDR> ();
    mapper.AddCommonType<Sequence<CIDR>> ();
    mapper.AddCommonType<DateTime> ();
    mapper.AddCommonType<optional<DateTime>> ();
    mapper.AddCommonType<Set<GUID>> ();
    mapper.AddCommonType<optional<Set<GUID>>> ();
    mapper.AddCommonType<Device::DeviceType> ();
    mapper.AddCommonType<Set<Device::DeviceType>> ();
    mapper.AddCommonType<optional<Set<Device::DeviceType>>> ();
    mapper.AddCommonType<optional<String>> ();
    mapper.AddCommonType<optional<float>> ();
    mapper.AddCommonType<Collection<String>> ();
    mapper.AddCommonType<Sequence<String>> ();
    mapper.AddCommonType<Set<String>> ();
    mapper.AddCommonType<optional<Set<String>>> ();
    mapper.AddCommonType<URI> ();
    mapper.AddCommonType<optional<URI>> ();
    mapper.AddCommonType<Set<GUID>> ();
    mapper.AddCommonType<optional<Set<GUID>>> ();
    mapper += SeenType::kMapper;
    mapper += UserOverridesType::kMapper;
    mapper.AddCommonType<optional<UserOverridesType>> ();
    mapper += Common::PrioritizedNames::kMapper;

    mapper.AddClass<NetworkAttachmentInfo> ({
        {"hardwareAddresses"sv, &NetworkAttachmentInfo::hardwareAddresses},
        {"localAddresses"sv, &NetworkAttachmentInfo::localAddresses},
    });
    mapper.AddCommonType<Mapping<GUID, NetworkAttachmentInfo>> ();
    mapper += PingsType::kMapper;
    mapper.AddCommonType<Mapping<InternetAddress, PingsType>> ();
    mapper.AddCommonType<optional<Mapping<InternetAddress, PingsType>>> ();

    mapper.AddClass<Device> ({
        {"id"sv, &Device::fID},
        {"names"sv, &Device::fNames},
        {"type"sv, &Device::fTypes},
        {"seen"sv, &Device::fSeen},
        {"openPorts"sv, &Device::fOpenPorts},
        {"pings"sv, &Device::fPings},
        {"icon"sv, &Device::fIcon},
        {"manufacturer"sv, &Device::fManufacturer},
        {"attachedNetworks"sv, &Device::fAttachedNetworks},
        {"attachedNetworkInterfaces"sv, &Device::fAttachedNetworkInterfaces},
        {"presentationURL"sv, &Device::fPresentationURL},
        {"operatingSystem"sv, &Device::fOperatingSystem},
        {"aggregatesReversibly"sv, &Device::fAggregatesReversibly},
        {"aggregatesIrreversibly"sv, &Device::fAggregatesIrreversibly},
        {"userOverrides"sv, &Device::fUserOverrides},
#if qStroika_Foundation_Debug_AssertionsChecked
        {"debugProps"sv, &Device::fDebugProps},
#endif
    });
    mapper.AddCommonType<Sequence<Device>> ();
    return mapper;
}();

Set<String> Device::GetHardwareAddresses () const
{
    Set<String> result;
    for (const auto& iNet : fAttachedNetworks) {
        result += iNet.fValue.hardwareAddresses;
    }
    return result;
}

Set<InternetAddress> Device::GetInternetAddresses () const
{
    Set<InternetAddress> result;
    for (const auto& iNet : fAttachedNetworks) {
        result += iNet.fValue.localAddresses;
    }
    return result;
}

String Device::ToString () const
{
    return DataExchange::Variant::JSON::Writer{}.WriteAsString (Device::kMapper.FromObject (*this));
}

Device Device::Merge (const Device& baseDevice, const Device& priorityDevice)
{
    Device merged = baseDevice;
    for (const auto& i : priorityDevice.fNames) {
        merged.fNames.Add (i.fName, i.fPriority);
    }
    merged.fID = priorityDevice.fID;
    Memory::AccumulateIf (&merged.fTypes, priorityDevice.fTypes);
    Memory::CopyToIf (&merged.fIcon, priorityDevice.fIcon);
    MergeSeen_ (&merged.fSeen, priorityDevice.fSeen);
    Memory::CopyToIf (&merged.fManufacturer, priorityDevice.fManufacturer);
    merged.fAttachedNetworks.AddAll (priorityDevice.fAttachedNetworks); // @todo perhaps should MERGE these details...
    Memory::AccumulateIf (&merged.fOpenPorts, priorityDevice.fOpenPorts);
    MergePings_ (&merged.fPings, priorityDevice.fPings);
    Memory::CopyToIf (&merged.fPresentationURL, priorityDevice.fPresentationURL);
    Memory::AccumulateIf (&merged.fAttachedNetworkInterfaces, priorityDevice.fAttachedNetworkInterfaces);
    Memory::CopyToIf (&merged.fOperatingSystem, priorityDevice.fOperatingSystem);
    Memory::AccumulateIf (&merged.fAggregatesReversibly, priorityDevice.fAggregatesReversibly);
    Memory::AccumulateIf (&merged.fAggregatesIrreversibly, priorityDevice.fAggregatesIrreversibly);
    Memory::CopyToIf (&merged.fUserOverrides, priorityDevice.fUserOverrides); // for now, no need to look inside and accumulate because only one place can generate user-overrides - some special TBD database record - LGP 2022-09-14
#if qStroika_Foundation_Debug_AssertionsChecked
    if (priorityDevice.fDebugProps) {
        // copy sub-elements of debug props
        Mapping<String, VariantValue> newProps = NullCoalesce (merged.fDebugProps);
        for (auto i : *priorityDevice.fDebugProps) {
            newProps.Add (i);
        }
        merged.fDebugProps = newProps;
    }
#endif
    return merged;
}

Device Device::Rollup (const Device& rollupDevice, const Device& instanceDevice2Add)
{
    // The device seen last takes precedence in the merge (the second argument to Merge); one never seen, none
    optional<Range<DateTime>> rollupSeen   = rollupDevice.fSeen.EverSeen ();
    optional<Range<DateTime>> instanceSeen = instanceDevice2Add.fSeen.EverSeen ();
    Device d = (rollupSeen == nullopt or (instanceSeen and rollupSeen->GetUpperBound () < instanceSeen->GetUpperBound ()))
                   ? Merge (rollupDevice, instanceDevice2Add)
                   : Merge (instanceDevice2Add, rollupDevice);
    d.fID    = rollupDevice.fID; // regardless of dates, keep the rollupDevice GUID
    if (d.fAggregatesReversibly.has_value ()) {
        d.fAggregatesReversibly->Add (instanceDevice2Add.fID);
    }
    else {
        d.fAggregatesReversibly = Set<GUID>{instanceDevice2Add.fID};
    }
    d.fAggregatesIrreversibly = nullopt;
    return d;
}

/*
 ********************************************************************************
 ******************************* Model::History *********************************
 ********************************************************************************
 */
const ObjectVariantMapper History::kMapper = [] () {
    ObjectVariantMapper mapper;
    mapper += NetworkInterface::kMapper;
    mapper += Network::kMapper;
    mapper += Device::kMapper;
    mapper.AddSubClass<DeviceRow, Device> ({
        {"observer"sv, &DeviceRow::fObserver},
        {"run"sv, &DeviceRow::fRun},
        {"when"sv, &DeviceRow::fWhen, kOptionalDateRangeMapper_},
    });
    mapper.AddSubClass<NetworkRow, Network> ({
        {"observer"sv, &NetworkRow::fObserver},
        {"run"sv, &NetworkRow::fRun},
        {"when"sv, &NetworkRow::fWhen, kOptionalDateRangeMapper_},
    });
    mapper.AddSubClass<NetworkInterfaceRow, NetworkInterface> ({
        {"observer"sv, &NetworkInterfaceRow::fObserver},
        {"run"sv, &NetworkInterfaceRow::fRun},
        {"when"sv, &NetworkInterfaceRow::fWhen, kOptionalDateRangeMapper_},
    });
    mapper.AddCommonType<Sequence<DeviceRow>> ();
    mapper.AddCommonType<Sequence<NetworkRow>> ();
    mapper.AddCommonType<Sequence<NetworkInterfaceRow>> ();
    return mapper;
}();

/*
 ********************************************************************************
 **************************** Measurements::kMapper ******************************
 ********************************************************************************
 */
const ObjectVariantMapper Measurements::kMapper = [] () {
    ObjectVariantMapper mapper;
    mapper += Network::kMapper; // for the sets of addresses, address ranges and strings
    mapper.AddCommonType<optional<InternetAddress>> ();
    mapper.AddCommonType<optional<String>> ();
    mapper.AddCommonType<Measurements::Series::Kind> ();
    mapper.AddClass<Measurements::Series> ({
        {"kind"sv, &Measurements::Series::fKind},
        {"interfaces"sv, &Measurements::Series::fInterfaces},
        {"networkAddresses"sv, &Measurements::Series::fNetworkAddresses},
        {"gateways"sv, &Measurements::Series::fGateways},
        {"gatewayHardwareAddresses"sv, &Measurements::Series::fGatewayHardwareAddresses},
        {"target"sv, &Measurements::Series::fTarget},
        {"targetHardwareAddress"sv, &Measurements::Series::fTargetHardwareAddress},
        {"ssid"sv, &Measurements::Series::fSSID},
    });
    mapper.AddCommonType<optional<unsigned int>> ();
    mapper.AddCommonType<Sequence<optional<unsigned int>>> ();
    mapper.AddCommonType<optional<double>> ();
    mapper.AddCommonType<Sequence<optional<double>>> ();
    mapper.AddClass<Measurements::Day> ({
        {"id"sv, &Measurements::Day::fID}, // Database::Document::kID: names the document it is stored as
        {"observer"sv, &Measurements::Day::fObserver},
        {"series"sv, &Measurements::Day::fSeries},
        {"day"sv, &Measurements::Day::fDay},
        {"intervalSeconds"sv, &Measurements::Day::fIntervalSeconds},
        {"tried"sv, &Measurements::Day::fTried},
        {"answered"sv, &Measurements::Day::fAnswered},
        {"min"sv, &Measurements::Day::fMin},
        {"average"sv, &Measurements::Day::fAverage},
        {"max"sv, &Measurements::Day::fMax},
        {"p95"sv, &Measurements::Day::fP95},
        {"jitter"sv, &Measurements::Day::fJitter},
    });
    mapper.AddCommonType<Sequence<Measurements::Day>> ();
    mapper.AddCommonType<DateTime> ();
    mapper.AddCommonType<Sequence<double>> ();
    mapper.AddClass<Measurements::Recent> ({
        {"series"sv, &Measurements::Recent::fSeries},
        {"start"sv, &Measurements::Recent::fStart},
        {"seconds"sv, &Measurements::Recent::fSeconds},
        {"values"sv, &Measurements::Recent::fValues},
    });
    mapper.AddCommonType<Sequence<Measurements::Recent>> ();
    mapper.AddCommonType<Measurements::Health::Status> ();
    mapper.AddCommonType<optional<Measurements::Health::Status>> ();
    mapper.AddClass<Measurements::Health::Probed> ({
        {"kind"sv, &Measurements::Health::Probed::fKind},
        {"targets"sv, &Measurements::Health::Probed::fTargets},
        {"status"sv, &Measurements::Health::Probed::fStatus},
        {"roundTrip"sv, &Measurements::Health::Probed::fRoundTrip},
        {"lossPercent"sv, &Measurements::Health::Probed::fLossPercent},
        {"roundTripTrouble"sv, &Measurements::Health::Probed::fRoundTripTrouble},
        {"lossTrouble"sv, &Measurements::Health::Probed::fLossTrouble},
        {"usual"sv, &Measurements::Health::Probed::fUsual},
        {"soFar"sv, &Measurements::Health::Probed::fSoFar},
        {"slowAbove"sv, &Measurements::Health::Probed::fSlowAbove},
        {"badAbove"sv, &Measurements::Health::Probed::fBadAbove},
    });
    mapper.AddCommonType<Sequence<Measurements::Health::Probed>> ();
    mapper.AddCommonType<optional<Measurements::Series::Kind>> ();
    mapper.AddClass<Measurements::Health> ({
        {"hops"sv, &Measurements::Health::fHops},
        {"publicHosts"sv, &Measurements::Health::fPublicHosts},
        {"watchedDevices"sv, &Measurements::Health::fWatchedDevices},
        {"status"sv, &Measurements::Health::fStatus},
        {"troubleAt"sv, &Measurements::Health::fTroubleAt},
    });
    mapper.AddSubClass<Measurements::PastHealth, Measurements::Health> ({
        {"when"sv, &Measurements::PastHealth::fWhen, kDateRangeMapper_},
    });
    mapper.AddCommonType<Sequence<Measurements::PastHealth>> ();
    return mapper;
}();

/*
 ********************************************************************************
 ************************************ Event *************************************
 ********************************************************************************
 */
const ObjectVariantMapper Event::kMapper = [] () {
    ObjectVariantMapper mapper;
    mapper.AddCommonType<GUID> ();
    mapper.AddCommonType<optional<GUID>> ();
    mapper.AddCommonType<DateTime> ();
    mapper.AddClass<Event> ({
        {"id"sv, &Event::fID},
        {"when"sv, &Event::fWhen},
        {"text"sv, &Event::fText},
        {"network"sv, &Event::fNetwork},
        {"learnUsualAgain"sv, &Event::fLearnUsualAgain},
    });
    mapper.AddCommonType<Sequence<Event>> ();
    return mapper;
}();

/*
 ********************************************************************************
 ********************************** Settings ************************************
 ********************************************************************************
 */
Time::DurationSeconds Settings::Measurements::GetBurstDuration () const
{
    return Time::DurationSeconds{(fProbesPerBurst == 0 ? 0 : fProbesPerBurst - 1) * fProbeSpacingSeconds + fProbeTimeoutSeconds};
}

optional<String> Settings::FindProblem () const
{
    const Measurements& m = fMeasurements;
    if (m.fIntervalMinutes == 0 or 60 % m.fIntervalMinutes != 0) {
        return "intervalMinutes must divide an hour - 1, 2, 3, 4, 5, 6, 10, 12, 15, 20, 30 or 60"sv;
    }
    if (m.fProbesPerBurst < 1 or m.fProbesPerBurst > 1000) {
        return "probesPerBurst must be from 1 to 1000"sv;
    }
    if (not(m.fProbeSpacingSeconds >= 0.1 and m.fProbeSpacingSeconds <= 60)) {
        return "probeSpacingSeconds must be from 0.1 to 60"sv;
    }
    if (not(m.fProbeTimeoutSeconds >= 0.1 and m.fProbeTimeoutSeconds <= 30)) {
        return "probeTimeoutSeconds must be from 0.1 to 30"sv;
    }
    if (m.GetBurstDuration () >= chrono::minutes{m.fIntervalMinutes}) {
        return "A burst ({} s) must be shorter than the interval ({} s)"_f(m.GetBurstDuration ().count (), m.fIntervalMinutes * 60);
    }
    if (m.fSampleSeconds < 1 or m.fSampleSeconds > m.fIntervalMinutes * 60) {
        return "sampleSeconds must be from 1 to the interval ({} s)"_f(m.fIntervalMinutes * 60);
    }
    Set<InternetAddress> seen;
    for (const InternetAddress& h : m.fPublicHosts) {
        // as Stroika's Ping is (v3.0d25)
        if (h.GetAddressFamily () != InternetAddress::AddressFamily::V4) {
            return "Public hosts must be IPv4 addresses for now ({} is not)"_f(h);
        }
        if (seen.Contains (h)) {
            return "{} is a public host twice"_f(h);
        }
        seen += h;
    }
    return nullopt;
}

const ObjectVariantMapper Settings::kMapper = [] () {
    ObjectVariantMapper mapper;
    mapper.AddCommonType<InternetAddress> ();
    mapper.AddCommonType<Sequence<InternetAddress>> ();
    mapper.AddClass<Settings::Measurements> ({
        {"gateways"sv, &Settings::Measurements::fGateways},
        {"isp"sv, &Settings::Measurements::fISP},
        {"internet"sv, &Settings::Measurements::fInternet},
        {"dns"sv, &Settings::Measurements::fDNS},
        {"wifi"sv, &Settings::Measurements::fWiFi},
        {"traffic"sv, &Settings::Measurements::fTraffic},
        {"watchedDevices"sv, &Settings::Measurements::fWatchedDevices},
        {"automaticPublicHosts"sv, &Settings::Measurements::fAutomaticPublicHosts},
        {"publicHosts"sv, &Settings::Measurements::fPublicHosts},
        {"intervalMinutes"sv, &Settings::Measurements::fIntervalMinutes},
        {"probesPerBurst"sv, &Settings::Measurements::fProbesPerBurst},
        {"probeSpacingSeconds"sv, &Settings::Measurements::fProbeSpacingSeconds},
        {"probeTimeoutSeconds"sv, &Settings::Measurements::fProbeTimeoutSeconds},
        {"sampleSeconds"sv, &Settings::Measurements::fSampleSeconds},
    });
    mapper.AddClass<Settings> ({
        {"measurements"sv, &Settings::fMeasurements},
    });
    return mapper;
}();

/*
 ********************************************************************************
 ****************************** InstanceSettings ********************************
 ********************************************************************************
 */
const ObjectVariantMapper InstanceSettings::kMapper = [] () {
    ObjectVariantMapper mapper;
    mapper.AddCommonType<filesystem::path> ();
    mapper.AddCommonType<optional<filesystem::path>> ();
    mapper.AddCommonType<optional<String>> ();
    mapper.AddCommonType<optional<unsigned int>> ();
    mapper.AddCommonType<Time::DateTime> ();
    mapper.AddClass<InstanceSettings::HTTPS::Certificate> ({
        {"file"sv, &InstanceSettings::HTTPS::Certificate::fFile},
        {"madeByWTF"sv, &InstanceSettings::HTTPS::Certificate::fMadeByWTF},
        {"expires"sv, &InstanceSettings::HTTPS::Certificate::fExpires},
    });
    mapper.AddCommonType<optional<InstanceSettings::HTTPS::Certificate>> ();
    mapper.AddClass<InstanceSettings::HTTPS> ({
        {"port"sv, &InstanceSettings::HTTPS::fPort},
        {"problem"sv, &InstanceSettings::HTTPS::fProblem},
        {"certificate"sv, &InstanceSettings::HTTPS::fCertificate},
    });
    mapper.AddCommonType<optional<InstanceSettings::HTTPS>> ();
    mapper.AddCommonType<InstanceSettings::Database::Kind> ();
    mapper.AddClass<InstanceSettings::Database> ({
        {"kind"sv, &InstanceSettings::Database::fKind},
        {"path"sv, &InstanceSettings::Database::fPath},
    });
    mapper.AddClass<InstanceSettings::Logging> ({
        {"toSystemLog"sv, &InstanceSettings::Logging::fToSystemLog},
        {"toStdOut"sv, &InstanceSettings::Logging::fToStdOut},
    });
    mapper.AddClass<InstanceSettings> ({
        {"settingsFile"sv, &InstanceSettings::fSettingsFile},
        {"dataDirectory"sv, &InstanceSettings::fDataDirectory},
        {"webServerPort"sv, &InstanceSettings::fWebServerPort},
        {"webServerProblem"sv, &InstanceSettings::fWebServerProblem},
        {"https"sv, &InstanceSettings::fHTTPS},
        {"database"sv, &InstanceSettings::fDatabase},
        {"backupFile"sv, &InstanceSettings::fBackupFile},
        {"logging"sv, &InstanceSettings::fLogging},
    });
    return mapper;
}();

/*
 ********************************************************************************
 ******************* DeviceSortParameters::SearchTerm ***************************
 ********************************************************************************
 */
String DeviceSortParameters::SearchTerm::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "by: "sv << Characters::ToString (fBy) << ", "sv;
    if (fAscending) {
        sb << "ascending: "sv << fAscending;
    }
    sb << "}"sv;
    return sb;
}

/*
 ********************************************************************************
 *************************** DeviceSortParameters *******************************
 ********************************************************************************
 */
String DeviceSortParameters::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "searchTerms: "sv << fSearchTerms << ", "sv;
    if (fCompareNetwork) {
        sb << "compareNetwork: "sv << fCompareNetwork;
    }
    sb << "}"sv;
    return sb;
}

const ObjectVariantMapper DeviceSortParameters::kMapper = [] () {
    ObjectVariantMapper mapper;

    mapper.AddCommonType<DeviceSortParameters::SearchTerm::By> ();
    mapper.AddCommonType<optional<bool>> ();
    mapper.AddCommonType<optional<String>> ();
    mapper.AddClass<DeviceSortParameters::SearchTerm> ({
        {"by"sv, &DeviceSortParameters::SearchTerm::fBy},
        {"ascending"sv, &DeviceSortParameters::SearchTerm::fAscending},
    });
    mapper.AddCommonType<Sequence<DeviceSortParameters::SearchTerm>> ();
    mapper.AddClass<DeviceSortParameters> ({
        {"searchTerms"sv, &DeviceSortParameters::fSearchTerms},
        {"compareNetwork"sv, &DeviceSortParameters::fCompareNetwork},
    });
    return mapper;
}();

/*
 ********************************************************************************
 ****************************** Model::Operations *******************************
 ********************************************************************************
 */
const ObjectVariantMapper Operations::kMapper = [] () {
    ObjectVariantMapper mapper;

    mapper.AddCommonType<optional<String>> ();
    mapper.AddCommonType<Sequence<double>> ();
    mapper.AddCommonType<Time::Duration> ();
    mapper.AddClass<Operations::TraceRouteResults::Hop> ({
        {"timeToHop"sv, &Operations::TraceRouteResults::Hop::fTime},
        {"address"sv, &Operations::TraceRouteResults::Hop::fAddress},
    });
    mapper.AddCommonType<Sequence<Operations::TraceRouteResults::Hop>> ();
    mapper.AddClass<Operations::TraceRouteResults> ({
        {"hops"sv, &Operations::TraceRouteResults::fHops},
    });
    mapper.AddClass<Operations::DNSLookupResults> ({
        {"result"sv, &Operations::DNSLookupResults::fResult},
        {"lookup-time"sv, &Operations::DNSLookupResults::fLookupTime},
    });
    return mapper;
}();

/*
 ********************************************************************************
 ********************************* Model::About *********************************
 ********************************************************************************
 */
String About::APIServerInfo::ComponentInfo::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "name: "sv << fName;
    sb << ", version: "sv << fVersion;
    sb << ", URL: "sv << fURL;
    sb << "}"sv;
    return sb;
}

String About::APIServerInfo::CurrentMachine::ToString () const
{
    StringBuilder sb;
    sb << "{";
    sb << "Device: " << fDevice;
    sb << ", Operating-System: " << fOperatingSystem;
    sb << ", machine-Uptime: " << fMachineUptime;
    sb << ", total-CPU-Usage: " << fTotalCPUUsage;
    sb << ", run-Q-Length: " << fRunQLength;
    sb << "}"sv;
    return sb;
}

String About::APIServerInfo::CurrentProcess::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "processUptime: "sv << fProcessUptime;
    sb << ", averageCPUTimeUsed: "sv << fAverageCPUTimeUsed;
    sb << ", workingOrResidentSetSize: "sv << fWorkingOrResidentSetSize;
    sb << ", combinedIOReadRate: "sv << fCombinedIOReadRate;
    sb << ", combinedIOWriteRate: "sv << fCombinedIOWriteRate;
    sb << "}"sv;
    return sb;
}

String About::APIServerInfo::APIEndpoint::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "callsCompleted: "sv << fCallsCompleted;
    sb << ", errors: "sv << fErrors;
    sb << ", callTimes: "sv << fCallTimes;
    sb << ", medianRunningAPITasks: "sv << fMedianRunningAPITasks;
    sb << "}"sv;
    return sb;
}

String About::APIServerInfo::WebServer::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "threadPool: {"sv;
    sb << ", threads: " << fThreadPool.fThreads;
    sb << ", tasksStillQueued: " << fThreadPool.fTasksStillQueued;
    sb << ", averageTaskRunTime: " << fThreadPool.fAverageTaskRunTime;
    sb << "}}"sv;
    return sb;
}

String About::APIServerInfo::Database::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "reads: "sv << fReads;
    sb << ", writes: "sv << fWrites;
    sb << ", errors: "sv << fErrors;
    sb << ", readDurationStats: "sv << fReadDurationStats;
    sb << ", writeDurationStats: "sv << fWriteDurationStats;
    sb << ", fileSize: "sv << fFileSize;
    sb << "}"sv;
    return sb;
}

String About::APIServerInfo::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "version: "sv << fVersion;
    sb << ", debug-build: "sv << fDebugBuild;
    sb << ", component-versions: "sv << fComponentVersions;
    sb << ", current-machine: "sv << fCurrentMachine;
    sb << ", current-process: "sv << fCurrentProcess;
    sb << ", API-Endpoint: "sv << fAPIEndpoint;
    sb << ", webServer: "sv << fWebServer;
    sb << ", database: "sv << fDatabase;
    sb << "}"sv;
    return sb;
}

String About::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "Overall-Application-Version: "sv << fOverallApplicationVersion;
    sb << ", API-Server-Info: "sv << fAPIServerInfo;
    if (fHealthStatus) {
        sb << ", healthStatus: "sv << fHealthStatus;
    }
    sb << "}"sv;
    return sb;
}

const ObjectVariantMapper About::kMapper = [] () {
    ObjectVariantMapper mapper;

    mapper += HealthStatus::kMapper;
    mapper.AddCommonType<optional<HealthStatus>> ();

    mapper.AddCommonType<Math::CommonStatistics<Duration>> ();

    mapper += OperatingSystem::kMapper;

    mapper.AddCommonType<optional<double>> ();

    mapper.Add<Version> ([] ([[maybe_unused]] const ObjectVariantMapper& mapper,
                             const Version*                              obj) -> VariantValue { return obj->AsPrettyVersionString (); },
                         [] ([[maybe_unused]] const ObjectVariantMapper& mapper, const VariantValue& d, Version* intoObj) -> void {
                             *intoObj = Version::FromPrettyVersionString (d.As<String> ());
                         });

    mapper.AddClass<About::APIServerInfo::ComponentInfo> ({
        {"name"sv, &About::APIServerInfo::ComponentInfo::fName},
        {"version"sv, &About::APIServerInfo::ComponentInfo::fVersion},
        {"URL"sv, &About::APIServerInfo::ComponentInfo::fURL},
    });
    mapper.AddCommonType<Sequence<About::APIServerInfo::ComponentInfo>> ();

    mapper.AddCommonType<optional<GUID>> ();
    mapper.AddClass<About::APIServerInfo::CurrentMachine> ({
        {"device"sv, &About::APIServerInfo::CurrentMachine::fDevice},
        {"operatingSystem"sv, &About::APIServerInfo::CurrentMachine::fOperatingSystem},
        {"machineUptime"sv, &About::APIServerInfo::CurrentMachine::fMachineUptime},
        {"totalCPUUsage"sv, &About::APIServerInfo::CurrentMachine::fTotalCPUUsage},
        {"runQLength"sv, &About::APIServerInfo::CurrentMachine::fRunQLength},
    });

    mapper.AddClass<About::APIServerInfo::CurrentProcess> ({
        {"processUptime"sv, &About::APIServerInfo::CurrentProcess::fProcessUptime},
        {"averageCPUTimeUsed"sv, &About::APIServerInfo::CurrentProcess::fAverageCPUTimeUsed},
        {"workingOrResidentSetSize"sv, &About::APIServerInfo::CurrentProcess::fWorkingOrResidentSetSize},
        {"combinedIOReadRate"sv, &About::APIServerInfo::CurrentProcess::fCombinedIOReadRate},
        {"combinedIOWriteRate"sv, &About::APIServerInfo::CurrentProcess::fCombinedIOWriteRate},
    });

    mapper.AddCommonType<optional<float>> ();
    mapper.AddClass<About::APIServerInfo::APIEndpoint> ({
        {"callsCompleted"sv, &About::APIServerInfo::APIEndpoint::fCallsCompleted},
        {"errors"sv, &About::APIServerInfo::APIEndpoint::fErrors},
        {"callTimes"sv, &About::APIServerInfo::APIEndpoint::fCallTimes},
        {"medianRunningAPITasks"sv, &About::APIServerInfo::APIEndpoint::fMedianRunningAPITasks},
    });
    mapper.AddCommonType<optional<About::APIServerInfo::APIEndpoint>> ();

    mapper.AddClass<About::APIServerInfo::WebServer::ThreadPool> ({
        {"threads"sv, &About::APIServerInfo::WebServer::ThreadPool::fThreads},
        {"tasksStillQueued"sv, &About::APIServerInfo::WebServer::ThreadPool::fTasksStillQueued},
        {"averageTaskRunTime"sv, &About::APIServerInfo::WebServer::ThreadPool ::fAverageTaskRunTime},
    });

    mapper.AddClass<About::APIServerInfo::WebServer::ConnectionStatistics> ({
        {"open"sv, &About::APIServerInfo::WebServer::ConnectionStatistics::fNumberOfOpenConnections},
        {"active"sv, &About::APIServerInfo::WebServer::ConnectionStatistics::fNumberOfActiveConnections},
        {"openConnectionsLifetime"sv, &About::APIServerInfo::WebServer::ConnectionStatistics::fDurationOfOpenConnections},
        {"openConnectionsRequests"sv, &About::APIServerInfo::WebServer::ConnectionStatistics::fDurationOfOpenConnectionsRequests},
        {"activeConnectionsRequests"sv, &About::APIServerInfo::WebServer::ConnectionStatistics::fDurationOfActiveConnectionsRequests},
        {"piningForTheFjords"sv, &About::APIServerInfo::WebServer::ConnectionStatistics::fConnectionsPiningForTheFjords},
    });

    mapper.AddClass<About::APIServerInfo::WebServer> ({
        {"threadPool"sv, &About::APIServerInfo::WebServer::fThreadPool},
        {"connections"sv, &About::APIServerInfo::WebServer::fConnections},
    });
    mapper.AddCommonType<optional<About::APIServerInfo::WebServer>> ();

    mapper.AddClass<About::APIServerInfo::Database> ({
        {"reads"sv, &About::APIServerInfo::Database::fReads},
        {"writes"sv, &About::APIServerInfo::Database::fWrites},
        {"errors"sv, &About::APIServerInfo::Database::fErrors},
        {"readDurationStats"sv, &About::APIServerInfo::Database::fReadDurationStats},
        {"writeDurationStats"sv, &About::APIServerInfo::Database::fWriteDurationStats},
        {"fileSize"sv, &About::APIServerInfo::Database::fFileSize},
    });
    mapper.AddCommonType<optional<About::APIServerInfo::Database>> ();

    mapper.AddClass<About::APIServerInfo> ({
        {"version"sv, &About::APIServerInfo::fVersion},
        {"debugBuild"sv, &About::APIServerInfo::fDebugBuild},
        {"componentVersions"sv, &About::APIServerInfo::fComponentVersions},
        {"currentMachine"sv, &About::APIServerInfo::fCurrentMachine},
        {"currentProcess"sv, &About::APIServerInfo::fCurrentProcess},
        {"apiEndpoint"sv, &About::APIServerInfo::fAPIEndpoint},
        {"webServer"sv, &About::APIServerInfo::fWebServer},
        {"database"sv, &About::APIServerInfo::fDatabase},
    });

    mapper.AddClass<About> ({
        {"applicationVersion"sv, &About::fOverallApplicationVersion},
        {"serverInfo"sv, &About::fAPIServerInfo},
        {"healthstatus"sv, &About::fHealthStatus},
    });

    return mapper;
}();
