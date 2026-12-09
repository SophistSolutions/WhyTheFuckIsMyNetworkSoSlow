/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _WhyTheFuckIsMyNetworkSoSlow_BackendApp_Discovery_Measurements_inl_
#define _WhyTheFuckIsMyNetworkSoSlow_BackendApp_Discovery_Measurements_inl_ 1

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */

namespace Stroika::Foundation::Common {
    template <>
    constexpr EnumNames<WhyTheFuckIsMyNetworkSoSlow::BackendApp::Discovery::MeasurementSeries::Kind>
        DefaultNames<WhyTheFuckIsMyNetworkSoSlow::BackendApp::Discovery::MeasurementSeries::Kind>::k{
            EnumNames<WhyTheFuckIsMyNetworkSoSlow::BackendApp::Discovery::MeasurementSeries::Kind>::BasicArrayInitializer{{
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::Discovery::MeasurementSeries::Kind::eGateway, L"Gateway"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::Discovery::MeasurementSeries::Kind::eISP, L"ISP"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::Discovery::MeasurementSeries::Kind::eInternet, L"Internet"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::Discovery::MeasurementSeries::Kind::eDevice, L"Device"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::Discovery::MeasurementSeries::Kind::eWiFiSignalQuality, L"WiFi-Signal-Quality"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::Discovery::MeasurementSeries::Kind::eWiFiReceiveRate, L"WiFi-Receive-Rate"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::Discovery::MeasurementSeries::Kind::eWiFiTransmitRate, L"WiFi-Transmit-Rate"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::Discovery::MeasurementSeries::Kind::eBytesReceived, L"Bytes-Received"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::Discovery::MeasurementSeries::Kind::eBytesSent, L"Bytes-Sent"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::Discovery::MeasurementSeries::Kind::eErrors, L"Errors"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::Discovery::MeasurementSeries::Kind::ePacketsDropped, L"Packets-Dropped"},
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::Discovery::MeasurementSeries::Kind::eTCPRetransmits, L"TCP-Retransmits"},
            }}};
}

#endif /*_WhyTheFuckIsMyNetworkSoSlow_BackendApp_Discovery_Measurements_inl_*/
