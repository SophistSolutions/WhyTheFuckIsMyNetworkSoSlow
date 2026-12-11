/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2021.  All rights reserved
 */
#ifndef _WhyTheFuckIsMyNetworkSoSlow_BackendApp_WebServices_Model_inl_
#define _WhyTheFuckIsMyNetworkSoSlow_BackendApp_WebServices_Model_inl_ 1

/*
********************************************************************************
***************************** Implementation Details ***************************
********************************************************************************
*/

namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model {

    /*
     ********************************************************************************
     ************************ WebServices::Model::Network ***************************
     ********************************************************************************
     */
    inline Network::Network (const Set<CIDR>& nas)
        : fNetworkAddresses{nas}
    {
    }

}

namespace Stroika::Foundation::Common {
    template <>
    constexpr EnumNames<WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Device::DeviceType>
        DefaultNames<WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Device::DeviceType>::k{
            EnumNames<WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Device::DeviceType>::BasicArrayInitializer{{
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Device::DeviceType::eMediaPlayer, L"Media-Player"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Device::DeviceType::eNetworkAttachedStorage,
                 L"Network-Attached-Storage"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Device::DeviceType::eNetworkInfrastructure,
                 L"Network-Infrastructure"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Device::DeviceType::ePC, L"Personal-Computer"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Device::DeviceType::ePhone, L"Phone"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Device::DeviceType::ePrinter, L"Printer"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Device::DeviceType::eRouter, L"Router"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Device::DeviceType::eSpeaker, L"Speaker"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Device::DeviceType::eTablet, L"Tablet"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Device::DeviceType::eTV, L"TV"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Device::DeviceType::eVirtualMachine, L"Virtual-Machine"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Device::DeviceType::eWTFCollector, L"WTFIMNSS-Collector"},
            }}};

    template <>
    constexpr EnumNames<WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::DeviceSortParameters::SearchTerm::By>
        DefaultNames<WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::DeviceSortParameters::SearchTerm::By>::k{
            EnumNames<WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::DeviceSortParameters::SearchTerm::By>::BasicArrayInitializer{{
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::DeviceSortParameters::SearchTerm::By::eAddress, L"Address"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::DeviceSortParameters::SearchTerm::By::ePriority, L"Priority"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::DeviceSortParameters::SearchTerm::By::eName, L"Name"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::DeviceSortParameters::SearchTerm::By::eType, L"Type"},
            }}};

    template <>
    constexpr EnumNames<WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Network::IdentifiedBy>
        DefaultNames<WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Network::IdentifiedBy>::k{
            EnumNames<WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Network::IdentifiedBy>::BasicArrayInitializer{{
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Network::IdentifiedBy::eGatewayHardwareAddress,
                 L"Gateway-Hardware-Address"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Network::IdentifiedBy::eAddressRangeAndGateway,
                 L"Address-Range-And-Gateway"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Network::IdentifiedBy::eAddressRangeGatewayAndInterface,
                 L"Address-Range-Gateway-And-Interface"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Network::IdentifiedBy::eAddressRangeAndInterface,
                 L"Address-Range-And-Interface"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Network::IdentifiedBy::eInterface, L"Interface"},
            }}};

    template <>
    constexpr EnumNames<WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Measurements::Series::Kind> DefaultNames<
        WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Measurements::Series::Kind>::k{
        EnumNames<WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Measurements::Series::Kind>::BasicArrayInitializer{{
            {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Measurements::Series::Kind::eGateway, L"Gateway"},
            {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Measurements::Series::Kind::eISP, L"ISP"},
            {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Measurements::Series::Kind::eInternet, L"Internet"},
            {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Measurements::Series::Kind::eDevice, L"Device"},
            {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Measurements::Series::Kind::eWiFiSignalQuality,
             L"WiFi-Signal-Quality"},
            {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Measurements::Series::Kind::eWiFiReceiveRate,
             L"WiFi-Receive-Rate"},
            {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Measurements::Series::Kind::eWiFiTransmitRate,
             L"WiFi-Transmit-Rate"},
            {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Measurements::Series::Kind::eBytesReceived, L"Bytes-Received"},
            {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Measurements::Series::Kind::eBytesSent, L"Bytes-Sent"},
            {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Measurements::Series::Kind::eErrors, L"Errors"},
            {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Measurements::Series::Kind::ePacketsDropped, L"Packets-Dropped"},
            {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Measurements::Series::Kind::eTCPRetransmits, L"TCP-Retransmits"},
        }}};

    template <>
    constexpr EnumNames<WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Measurements::Health::Status>
        DefaultNames<WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Measurements::Health::Status>::k{
            EnumNames<WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Measurements::Health::Status>::BasicArrayInitializer{{
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Measurements::Health::Status::eNone, L"None"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Measurements::Health::Status::eNormal, L"Normal"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Measurements::Health::Status::eSlow, L"Slow"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Measurements::Health::Status::eBad, L"Bad"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::Measurements::Health::Status::eDown, L"Down"},
            }}};

    template <>
    constexpr EnumNames<WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::InstanceSettings::Database::Kind>
        DefaultNames<WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::InstanceSettings::Database::Kind>::k{
            EnumNames<WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::InstanceSettings::Database::Kind>::BasicArrayInitializer{{
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::InstanceSettings::Database::Kind::eSQLite, L"SQLite"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::InstanceSettings::Database::Kind::eJSONFile, L"JSON-File"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices::Model::InstanceSettings::Database::Kind::eJSONDirectory,
                 L"JSON-Directory"},
            }}};
}

#endif /*_WhyTheFuckIsMyNetworkSoSlow_BackendApp_WebServices_Model_inl_*/
