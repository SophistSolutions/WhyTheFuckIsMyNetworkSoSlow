/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2021.  All rights reserved
 */
#ifndef _WhyTheFuckIsMyNetworkSoSlow_BackendApp_Common_AppConfiguration_h_
#define _WhyTheFuckIsMyNetworkSoSlow_BackendApp_Common_AppConfiguration_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/DataExchange/ObjectVariantMapper.h"
#include "Stroika/Foundation/DataExchange/OptionsFile.h"
#include "Stroika/Foundation/Execution/ModuleGetterSetter.h"
#include "Stroika/Foundation/IO/Network/Port.h"

/**
 *
 */

namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::Common {

    using namespace std;
    using namespace Stroika::Foundation;

    /**
     *  \brief WTF's data directory: AppSettings.json, and the database and its backup when AppSettings names them by relative
     *         paths (as by default).
     *
     *  By default IO::FileSystem::WellKnownLocations::GetApplicationData () / "WhyTheFuckIsMyNetworkSoSlow"
     *  (C:\ProgramData\WhyTheFuckIsMyNetworkSoSlow, /var/opt/WhyTheFuckIsMyNetworkSoSlow); the command line's --data-dir
     *  names another, so that two instances, each with its own settings, database and port, can run on one host.
     */
    filesystem::path GetDataDirectory ();

    /**
     *  \brief Make dir (made absolute) the data directory GetDataDirectory () returns.
     *
     *  \req Called before anything reads the data directory - before gAppConfiguration is first used
     */
    void SetDataDirectory (const filesystem::path& dir);

    /**
     *  This is the type of object stored in configuration.
     */
    struct AppConfigurationType {
        optional<IO::Network::PortType>        WebServerPort;
        static constexpr IO::Network::PortType kWebServerPort_Default = 80;

        struct Logging {
            optional<bool>        ToStdOut;
            static constexpr bool kToStdOut_Default = false;
#if qStroika_HasComponent_syslog
            optional<bool>        ToSysLog;
            static constexpr bool kToSysLog_Default = true;
#endif
#if qStroika_Platform_Windows
            optional<bool>        ToWindowsEventLog;
            static constexpr bool kToWindowsEventLog_Default = true;
#endif
        };
        optional<Logging> fLogging;

        struct SingleFileJSONStorage {
            /**
             * Where the file is stored.
             */
            filesystem::path fFile;
        };
        struct DirectoryJSONStorage final {
            /**
             * The directory where the files are stored.
             */
            filesystem::path fRoot;
        };
        struct SQLiteStorage {
            /**
             * Where the file is stored.
             */
            filesystem::path fFile;
        };
        using DatabaseConfigurationType = variant<monostate, SingleFileJSONStorage, DirectoryJSONStorage, SQLiteStorage>;
        DatabaseConfigurationType fDatabase;

        /**
         * If present, the DB is peridocally backed up to the file specified.
         */
        struct BackupData {
            /**
             * Where the file is stored.
             * 
             * @todo TBD how often to backup.
             */
            filesystem::path fFile;
        };
        optional<BackupData> fBackupData;

        /**
         * Utility to reload from a JSON file, which is easier to edit/view.
         */
        struct DBStartupLoadFrom {
            /**
             * If present, load from this file.
             */
            optional<filesystem::path> fFile;
        };
        optional<DBStartupLoadFrom> fStartupLoadFrom;

        static const DataExchange::ObjectVariantMapper kMapper;
    };

    namespace Private_ {
        struct AppConfiguration_Storage_IMPL_ {
            AppConfiguration_Storage_IMPL_ ();
            AppConfigurationType      Get () const;
            void                      Set (const AppConfigurationType& v);
            DataExchange::OptionsFile fOptionsFile_;
            AppConfigurationType      fActualCurrentConfigData_;
        };
    }
    /**
     *  gAppConfiguration is automatically internally synchronized ... - just call update / set / get to access options freely.
     */
    inline Execution::ModuleGetterSetter<AppConfigurationType, Private_::AppConfiguration_Storage_IMPL_> gAppConfiguration;

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "AppConfiguration.inl"

#endif /*_WhyTheFuckIsMyNetworkSoSlow_BackendApp_Common_AppConfiguration_h_*/
