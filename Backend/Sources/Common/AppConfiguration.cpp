/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <atomic>

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/IO/FileSystem/WellKnownLocations.h"
#include "Stroika/Foundation/IO/Network/Transfer/Connection.h"

#include "AppConfiguration.h"

using namespace std;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::Execution;

using namespace WhyTheFuckIsMyNetworkSoSlow;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::Common;

// Comment this in to turn on aggressive noisy DbgTrace in this module
//#define USE_NOISY_TRACE_IN_THIS_MODULE_ 1

using WhyTheFuckIsMyNetworkSoSlow::BackendApp::Common::AppConfigurationType;
using WhyTheFuckIsMyNetworkSoSlow::BackendApp::Common::Private_::AppConfiguration_Storage_IMPL_;

/*
 ********************************************************************************
 ************************* Common::GetDataDirectory *****************************
 ********************************************************************************
 */
namespace {
    // Set at most once, at startup, before anything reads it - and so before other threads exist: no lock needed
    optional<filesystem::path> sDataDirectory_;
#if qStroika_Foundation_Debug_AssertionsChecked
    atomic<bool> sDataDirectoryRead_{false};
#endif
}

filesystem::path WhyTheFuckIsMyNetworkSoSlow::BackendApp::Common::GetDataDirectory ()
{
#if qStroika_Foundation_Debug_AssertionsChecked
    sDataDirectoryRead_ = true;
#endif
    return sDataDirectory_ ? *sDataDirectory_ : IO::FileSystem::WellKnownLocations::GetApplicationData () / "WhyTheFuckIsMyNetworkSoSlow";
}

/*
 ********************************************************************************
 ************************* Common::SetDataDirectory *****************************
 ********************************************************************************
 */
void WhyTheFuckIsMyNetworkSoSlow::BackendApp::Common::SetDataDirectory (const filesystem::path& dir)
{
#if qStroika_Foundation_Debug_AssertionsChecked
    Require (not sDataDirectoryRead_);
#endif
    sDataDirectory_ = filesystem::absolute (dir);
}

/*
 ********************************************************************************
 *************************** AppConfigurationType *******************************
 ********************************************************************************
 */
const ObjectVariantMapper AppConfigurationType::kMapper = [] () {
    // note - set fOmitNullEntriesInFromObject=false so easier review config file and see where values are defaulted/defaulting
    ObjectVariantMapper mapper;
    mapper.AddCommonType<optional<IO::Network::PortType>> ();
    mapper.AddClass<AppConfigurationType::Logging> (
        {
            {"ToStdOut"sv, &AppConfigurationType::Logging::ToStdOut},
#if qStroika_HasComponent_syslog
            {"ToSysLog"sv, &AppConfigurationType::Logging::ToSysLog},
#endif
#if qStroika_Platform_Windows
            {"ToWindowsEventLog"sv, &AppConfigurationType::Logging::ToWindowsEventLog},
#endif
        },
        {.fOmitNullEntriesInFromObject = false});
    mapper.AddCommonType<optional<AppConfigurationType::Logging>> ();

    mapper.AddClass<AppConfigurationType::HTTPS> (
        {
            {"Enabled"sv, &AppConfigurationType::HTTPS::Enabled},
            {"Port"sv, &AppConfigurationType::HTTPS::Port},
            {"CertificateFile"sv, &AppConfigurationType::HTTPS::CertificateFile},
            {"PrivateKeyFile"sv, &AppConfigurationType::HTTPS::PrivateKeyFile},
        },
        {.fOmitNullEntriesInFromObject = false});
    mapper.AddCommonType<optional<AppConfigurationType::HTTPS>> ();

    mapper.AddClass<SingleFileJSONStorage> ({{"File"sv, &SingleFileJSONStorage::fFile}}, {.fOmitNullEntriesInFromObject = false});
    mapper.AddClass<DirectoryJSONStorage> ({{"Root"sv, &DirectoryJSONStorage::fRoot}}, {.fOmitNullEntriesInFromObject = false});
    mapper.AddClass<SQLiteStorage> ({{"File"sv, &SQLiteStorage::fFile}}, {.fOmitNullEntriesInFromObject = false});

    // Treat a VARIANT as a Mapping (regular object) - but with only one of the values possible
    mapper.Add<DatabaseConfigurationType> (
        [] (const ObjectVariantMapper& mapper, const DatabaseConfigurationType* obj) -> VariantValue {
            if (auto sfj = get_if<SingleFileJSONStorage> (obj)) {
                Mapping<String, VariantValue> t;
                t.Add ("SingleFileJSONStorage"sv, mapper.FromObject (*sfj));
                return VariantValue{t};
            }
            else if (auto dfj = get_if<DirectoryJSONStorage> (obj)) {
                Mapping<String, VariantValue> t;
                t.Add ("DirectoryJSONStorage"sv, mapper.FromObject (*dfj));
                return VariantValue{t};
            }
            else if (auto msql = get_if<SQLiteStorage> (obj)) {
                Mapping<String, VariantValue> t;
                t.Add ("SQLiteStorage"sv, mapper.FromObject (*msql));
                return VariantValue{t};
            }
            return VariantValue{}; // monostate => empty/missing data
        },
        [] (const ObjectVariantMapper& mapper, const VariantValue& d, DatabaseConfigurationType* intoObj) -> void {
            Mapping<String, VariantValue> vv = d.As<Mapping<String, VariantValue>> ();
            if (auto sfj = vv.Lookup ("SingleFileJSONStorage"sv)) {
                *intoObj = mapper.ToObject<SingleFileJSONStorage> (*sfj);
            }
            else if (auto dfj = vv.Lookup ("DirectoryJSONStorage"sv)) {
                *intoObj = mapper.ToObject<DirectoryJSONStorage> (*dfj);
            }
            else if (auto msql = vv.Lookup ("SQLiteStorage"sv)) {
                *intoObj = mapper.ToObject<SQLiteStorage> (*msql);
            }
            else {
                *intoObj = DatabaseConfigurationType{}; // monostate
            }
        });

    mapper.AddClass<AppConfigurationType::BackupData> (
        {
            {"File"sv, &AppConfigurationType::BackupData::fFile},
        },
        {.fOmitNullEntriesInFromObject = false});
    mapper.AddCommonType<optional<AppConfigurationType::BackupData>> ();

    mapper.AddClass<AppConfigurationType::DBStartupLoadFrom> (
        {
            {"File"sv, &AppConfigurationType::DBStartupLoadFrom::fFile},
        },
        {.fOmitNullEntriesInFromObject = false});
    mapper.AddCommonType<optional<AppConfigurationType::DBStartupLoadFrom>> ();

    mapper.AddClass<AppConfigurationType> (
        {
            {"Logging"sv, &AppConfigurationType::fLogging},
            {"WebServerPort"sv, &AppConfigurationType::WebServerPort},
            {"HTTPS"sv, &AppConfigurationType::fHTTPS},
            {"Database"sv, &AppConfigurationType::fDatabase},
            {"BackupData"sv, &AppConfigurationType::fBackupData},
            {"StartupLoadFrom"sv, &AppConfigurationType::fStartupLoadFrom},
        },
        {.fOmitNullEntriesInFromObject = false});

    return mapper;
}();

IO::Network::PortType AppConfigurationType::GetHTTPPort () const
{
    return WebServerPort.value_or (kWebServerPort_Default);
}

optional<IO::Network::PortType> AppConfigurationType::GetHTTPSPort () const
{
    HTTPS https = fHTTPS.value_or (HTTPS{});
    if (not https.Enabled.value_or (HTTPS::kEnabled_Default)) {
        return nullopt;
    }
    if (https.Port) {
        return https.Port;
    }
    unsigned int byDefault = GetHTTPPort () + HTTPS::kDefaultPortAboveWebServerPort;
    if (byDefault > numeric_limits<IO::Network::PortType>::max ()) {
        Execution::Throw (Execution::Exception<>{"HTTPS needs a Port in AppSettings.json: by default it is WebServerPort + {}, which is above the highest port"_f(
            HTTPS::kDefaultPortAboveWebServerPort)});
    }
    return static_cast<IO::Network::PortType> (byDefault);
}

/*
 ********************************************************************************
 ******************** Private_::AppConfiguration_Storage_IMPL_ ******************
 ********************************************************************************
 */
namespace {
    OptionsFile mkOptionsFile_ ()
    {
        return OptionsFile{"AppSettings"sv, AppConfigurationType::kMapper, OptionsFile::kDefaultUpgrader,
                           [] (const String& moduleName, const String& fileSuffix) -> filesystem::path {
                               return GetDataDirectory () / (moduleName + fileSuffix).As<filesystem::path> ();
                           }};
    }
}

AppConfiguration_Storage_IMPL_::AppConfiguration_Storage_IMPL_ ()
    : fOptionsFile_{mkOptionsFile_ ()}
    , fActualCurrentConfigData_{fOptionsFile_.Read<AppConfigurationType> (AppConfigurationType{})}
{
    Set (fActualCurrentConfigData_); // assure derived data (and changed fields etc) up to date
}

AppConfigurationType AppConfiguration_Storage_IMPL_::Get () const
{
    return fActualCurrentConfigData_;
}

void AppConfiguration_Storage_IMPL_::Set (const AppConfigurationType& v)
{
    fActualCurrentConfigData_ = v;
    fOptionsFile_.Write (v);
}

/*
 ********************************************************************************
 ************************** Common::ReadAppConfiguration ************************
 ********************************************************************************
 */
AppConfigurationType BackendApp::Common::ReadAppConfiguration ()
{
    return mkOptionsFile_ ().Read<AppConfigurationType> (AppConfigurationType{}, OptionsFile::ReadFlags::eNoWriteIfChanged);
}
