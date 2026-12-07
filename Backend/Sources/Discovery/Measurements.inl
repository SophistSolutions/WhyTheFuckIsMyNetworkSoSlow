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
                {WhyTheFuckIsMyNetworkSoSlow::BackendApp::Discovery::MeasurementSeries::Kind::eInternet, L"Internet"},
            }}};
}

#endif /*_WhyTheFuckIsMyNetworkSoSlow_BackendApp_Discovery_Measurements_inl_*/
