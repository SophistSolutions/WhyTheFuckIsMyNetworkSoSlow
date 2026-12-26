/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <iostream>

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Debug/BackTrace.h"
#include "Stroika/Foundation/Debug/Fatal.h"
#include "Stroika/Foundation/Execution/CommandLine.h"
#include "Stroika/Foundation/Execution/Console.h"
#include "Stroika/Foundation/Execution/DefaultApplication.h"
#include "Stroika/Foundation/Execution/IntervalTimer.h"
#include "Stroika/Foundation/Execution/Module.h"
#include "Stroika/Foundation/Execution/SignalHandlers.h"
#include "Stroika/Foundation/Execution/Sleep.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/Execution/Users.h"
#include "Stroika/Foundation/Execution/WaitableEvent.h"
#if qStroika_Platform_Windows
#include "Stroika/Foundation/Execution/Platform/Windows/Exception.h"
#include "Stroika/Foundation/Execution/Platform/Windows/StructuredException.h"
#endif
#include "Stroika/Foundation/IO/FileSystem/FileOutputStream.h"
#include "Stroika/Foundation/IO/Network/SystemFirewall.h"
#include "Stroika/Foundation/IO/Network/Transfer/Connection.h"

#include "Common/AppConfiguration.h"

#include "AppVersion.h"

#include "Service.h"

using namespace std;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Execution;

using Execution::Logger;

using namespace WhyTheFuckIsMyNetworkSoSlow;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp;

namespace {
    void ShowUsage_ (const Main& m, const Execution::InvalidCommandLineArgument& e = {})
    {
        if (not e.As<String> ().empty ()) {
            cerr << "Error: " << e.As<String> () << endl << endl;
        }
        cerr << "Usage: " << m.GetServiceDescription ().fRegistrationName << " [options] where options can be :\n ";
        if (m.GetServiceIntegrationFeatures ().Contains (Main::ServiceIntegrationFeatures::eInstall)) {
            cerr << "\t--" << String{Main::CommandNames::kInstall}
                 << "               /* Install service (only when debugging - should use real installer like WIX) */" << endl;
            cerr << "\t--" << String{Main::CommandNames::kUnInstall}
                 << "             /* UnInstall service (only when debugging - should use real installer like WIX) */" << endl;
        }
        cerr << "\t--" << String{Main::CommandNames::kRunAsService}
             << "        /* Run this process as a service (doesn't exit until the serivce is done ...) */" << endl;
        cerr << "\t--" << String{Main::CommandNames::kRunDirectly} << "          /* Run this process as a directly (doesn't exit until the service is done or ARGUMENT TIMEOUT seconds elapsed ...) but not using service infrastructure */"
             << endl;
        cerr << "\t--" << String{Main::CommandNames::kStart} << "                 /* Service/Control Function: Start the service */" << endl;
        cerr << "\t--" << String{Main::CommandNames::kStop} << "                  /* Service/Control Function: Stop the service */" << endl;
        cerr << "\t--" << String{Main::CommandNames::kForcedStop}
             << "            /* Service/Control Function: Forced stop the service (after trying to normally stop) */" << endl;
        cerr << "\t--" << String{Main::CommandNames::kRestart}
             << "               /* Service/Control Function: Stop and then re-start the service (ok if already stopped) */" << endl;
        cerr << "\t--" << String{Main::CommandNames::kForcedRestart}
             << "         /* Service/Control Function: Stop (force if needed) and then re-start the service (ok if already stopped) */" << endl;
        cerr << "\t--" << String (Main::CommandNames::kReloadConfiguration) << "  /* Reload service configuration */" << endl;
        cerr << "\t--" << String{Main::CommandNames::kPause} << "                 /* Service/Control Function: Pause the service */" << endl;
        cerr << "\t--" << String{Main::CommandNames::kContinue} << "              /* Service/Control Function: Continue the paused service */" << endl;
        cerr << "\t--data-dir DIR          /* Keep AppSettings.json and the database in DIR, not the default data directory - to run a "
                "second instance, say, with --run-directly */"
             << endl;
        cerr << "\t--open-web-page         /* Open WTF's page in the browser, once WTF answers (as its Start menu shortcut on Windows "
                "does) */"
             << endl;
        cerr << "\t--Status                /* Service/Control Function: Print status of running service */ " << endl;
        cerr << "\t--Version               /* print this application version */ " << endl;
        cerr << "\t--help                  /* Print this help. */ " << endl;
        cerr << endl
             << "\tExtra unrecognized parameters for start/restart, and forcedrestart operations will be passed along to the actual "
                "service process"
             << endl;
        cerr << endl;
    }
}

namespace {
    /*
     *  Opens the page of the WTF running on this computer in the user's browser: on Windows, for the Start menu's shortcut, and
     *  the installer as it finishes (Installers/Installer.wix).
     *
     *  At the port AppSettings gives, so a shortcut to a fixed address would not do - and if some other program has http's, at
     *  https's, as WTF runs with either. The installer has only just started WTF, so this waits for it to answer; but not for
     *  long, and then opens the page anyway: the browser's error says more than nothing happening.
     *
     *  http's first: on this computer https protects nothing more, and with the certificate WTF makes by default, the browser would
     *  open on a warning.
     */
    void OpenWebPage_ ()
    {
        using namespace IO::Network;
        static constexpr Time::DurationSeconds kWaitAtMost_{30s};
        const auto                             settings = BackendApp::Common::ReadAppConfiguration ();

        Sequence<URI> pages{URI{"http"sv, URI::Authority{URI::Host{"localhost"sv}, settings.GetHTTPPort ()}, "/"sv}};
        if (optional<PortType> httpsPort = settings.GetHTTPSPort ()) {
            pages += URI{"https"sv, URI::Authority{URI::Host{"localhost"sv}, *httpsPort}, "/"sv};
        }
        // some other program may have the port
        auto isWTFs = [] (const URI& page) {
            try {
                Transfer::Connection::Ptr c = Transfer::Connection::New (Transfer::Connection::Options{.fCheckServerCertificate = false}); // by default, one WTF made
                c.SetTimeout (2s);
                return c.GET (page).GetDataTextInputStream ().ReadAll ().Contains ("WhyTheFuckIsMyNetworkSoSlow"sv); // its title
            }
            catch (...) {
                return false; // not answering, or not yet
            }
        };
        optional<URI>          answers;
        Time::TimePointSeconds giveUpAt = Time::GetTickCount () + kWaitAtMost_;
        while (not(answers = pages.First (isWTFs)) and Time::GetTickCount () < giveUpAt) {
            Execution::Sleep (500ms);
        }
        URI open = answers.value_or (pages[0]);
        DbgTrace ("Opening {} (answers={})"_f, open, answers.has_value ());
        try {
            Execution::OpenInDefaultApplication (open);
        }
        catch (...) {
            Execution::Throw (Execution::Exception<>{"Cannot open {} in a browser: {}"_f(open, current_exception ())});
        }
    }
}

int main (int argc, const char* argv[])
{
    Execution::CommandLine    args{argc, argv};
    Debug::TraceContextBumper ctx{"main", "argv={}"_f, args};
    DbgTrace ("Running as user {}"_f, GetCurrentUserName ());

#if qStroika_Foundation_Execution_Thread_SupportThreadStatistics
    [[maybe_unused]] auto&& cleanupReport = Execution::Finally (
        [] () noexcept { DbgTrace ("Exiting main with thread {} running"_f, Execution::Thread::GetStatistics ().fRunningThreads); });
#endif

    /*
     *  This allows for safe signals to be managed in a threadsafe way
     */
    SignalHandlerRegistry::SafeSignalsManager safeSignals;

    /*
     *  Setup basic (optional) error handling.
     */
#if qStroika_Platform_Windows
    Execution::Platform::Windows::RegisterDefaultHandler_invalid_parameter ();
    Execution::Platform::Windows::RegisterDefaultHandler_StructuredException ();
#endif
    Debug::RegisterDefaultFatalErrorHandlers (Execution::DefaultLoggingFatalErrorHandler);

    /*
     *  SetStandardCrashHandlerSignals not really needed, but helpful for many applications so you get a decent log message/debugging on crash.
     */
    SignalHandlerRegistry::sThe.SetStandardCrashHandlerSignals (SignalHandler{DefaultLoggingCrashSignalHandler, SignalHandler::Type::eInSignalHandler});

    /*
     *  Ignore SIGPIPE, whose default action would end WTF. Stroika's own sockets do not raise it, but two things here still can:
     *  libcurl, which does WTF's HTTP requests on Linux and macOS (@see CURLOPT_NOSIGNAL, on its corner cases), and writing to
     *  stdout or stderr, when that is a pipe whose reader has gone.
     */
#if qStroika_Platform_POSIX
    SignalHandlerRegistry::sThe.SetSignalHandlers (SIGPIPE, SignalHandlerRegistry::kIGNORED);
#endif

    /*
     *  Setup Logging to the OS logging facility.
     */
    Logger::Activator loggerActivation{Logger::Options{
        .fLogBufferingEnabled         = true,
        .fSuppressDuplicatesThreshold = 5min,
    }};

    /*
     * log to stdout, before reading into gAppConfiguration
     */
    Logger::sThe.SetAppenders (make_shared<Logger::StreamAppender> (
        IO::FileSystem::FileOutputStream::New (STDOUT_FILENO, IO::FileSystem::FileStream::AdoptFDPolicy::eDisconnectOnDestruction)));

    /*
     *  The command line: the service's commands (Main::CommandOptions) and WTF's own options - any other is an error
     */
    using StandardCommandLineOptions::kHelp;
    using StandardCommandLineOptions::kVersion;
    const CommandLine::Option           kDataDirOpt_{.fLongName = "data-dir"sv, .fSupportsArgument = true, .fHelpArgName = "DIR"sv};
    const CommandLine::Option           kOpenWebPageOpt_{.fLongName = "open-web-page"sv};
    optional<CommandLine::OptionValues> options;
    try {
        options = args.ApplyOptions (Sequence<CommandLine::Option>{Main::CommandOptions::kAll} +
                                     Sequence<CommandLine::Option>{kHelp, kVersion, kDataDirOpt_, kOpenWebPageOpt_});
    }
    catch (const Execution::InvalidCommandLineArgument& e) {
        cerr << "Error: " << e.As<String> () << " (--help lists the options)" << endl;
        return EXIT_FAILURE;
    }

    /*
     *  --data-dir: set before anything reads the data directory - AppSettings first
     */
    if (optional<String> dataDir = options->GetArgument (kDataDirOpt_)) {
        BackendApp::Common::SetDataDirectory (dataDir->As<filesystem::path> ());
    }

    if (options->Has (kOpenWebPageOpt_)) {
        Execution::Console::CloseOwnWindow (); // Windows gives it one when the shortcut or the installer starts it, and it has nothing to show there
        try {
            OpenWebPage_ ();
            return EXIT_SUCCESS;
        }
        catch (...) {
            cerr << "FAILED: " << Characters::ToString (current_exception ()) << endl;
            return EXIT_FAILURE;
        }
    }

    BackendApp::Common::gAppConfiguration.AssureLoaded ();

    /*
     * Setup Logger as configured
     */
    Logger::sThe.SetAppenders ([&] () {
        static const String kAppName_  = "WhyTheFuckIsMyNetworkSoSlow"sv;
        using LoggingConfigurationType = BackendApp::Common::AppConfigurationType::Logging;
        LoggingConfigurationType loggingConfig{BackendApp::Common::gAppConfiguration->fLogging.value_or (LoggingConfigurationType{})};
        Sequence<shared_ptr<Logger::IAppenderRep>> appenders;
        if (loggingConfig.ToStdOut.value_or (LoggingConfigurationType::kToStdOut_Default)) {
            appenders += make_shared<Logger::StreamAppender> (
                IO::FileSystem::FileOutputStream::New (STDOUT_FILENO, IO::FileSystem::FileStream::AdoptFDPolicy::eDisconnectOnDestruction));
        }
#if qStroika_HasComponent_syslog
        if (loggingConfig.ToSysLog.value_or (LoggingConfigurationType::kToSysLog_Default)) {
            appenders += make_shared<Logger::SysLogAppender> (kAppName_);
        }
#elif qStroika_Platform_Windows
        if (loggingConfig.ToWindowsEventLog.value_or (LoggingConfigurationType::kToWindowsEventLog_Default)) {
            appenders += make_shared<Logger::WindowsEventLogAppender> (kAppName_);
        }
#endif
        return appenders;
    }());

#if qStroika_Foundation_Debug_TraceToFile
    Logger::sThe.Log (Logger::eInfo, "Debugging Log2TraceFile: {}"_f, Debug::GetTraceFileName ());
#endif
    Logger::sThe.Log (Logger::eInfo, "Data directory: {}"_f, BackendApp::Common::GetDataDirectory ());

    /*
     *  Parse command line arguments, and start looking at options.
     */
    shared_ptr<Main::IServiceIntegrationRep> serviceIntegrationRep = Main::mkDefaultServiceIntegrationRep ();
    serviceIntegrationRep                                          = make_shared<Main::LoggerServiceWrapper> (serviceIntegrationRep);

    /*
     *  Windows Firewall rules, for this program:
     *      o   SSDP: without it, SSDP 'listen' discovery doesn't work - the messages don't make it to this service.
     *      o   The web page and API: without it, only this computer can open them. Inbound TCP on any port, so a changed
     *          WebServerPort needs no new rule; on Private and Domain networks only, as the API has no login (and Windows
     *          calls a network it does not know Public).
     *
     *  Made here, not by the installer: the service runs as LocalSystem, so it can always make them, and a --run-directly
     *  run from a build, as administrator, gets them too. Each names this exe, so each copy of WTF (the installed service,
     *  a build) has its own, and none removes another's. The .msi's uninstall deletes every rule of these names
     *  (Installers/Installer.wix, ssdpFirewallRuleName and webFirewallRuleName): keep the names the same.
     */
#if qStroika_Platform_Windows
    try {
        static constexpr Activity            kSettingUpFirewall_{"setting up firewall"sv};
        DeclareActivity                      da{&kSettingUpFirewall_};
        IO::Network::SystemFirewall::Manager firewall;
        firewall.Register (IO::Network::SystemFirewall::Rule{
            "WhyTheFuckIsMyNetworkSoSlow Receive SSDP Notify UDP Access Allowed"sv,
            "Allow UDP/multicast (NOTIFY) traffic for WhyTheFuckIsMyNetworkSoSlow so SSDP listen works (search works without this)"sv,
            "WhyTheFuckIsMyNetworkSoSlow"sv, Execution::GetEXEPath (), NET_FW_PROFILE2_ALL, NET_FW_RULE_DIR_IN, NET_FW_IP_PROTOCOL_UDP,
            "1900"sv, "*"sv, NET_FW_ACTION_ALLOW, true});
        firewall.Register (IO::Network::SystemFirewall::Rule{
            "WhyTheFuckIsMyNetworkSoSlow Web Page"sv,
            "Allow other computers on a private or domain network to open WhyTheFuckIsMyNetworkSoSlow's web page and API"sv, "WhyTheFuckIsMyNetworkSoSlow"sv,
            Execution::GetEXEPath (), static_cast<NET_FW_PROFILE_TYPE2> (NET_FW_PROFILE2_PRIVATE | NET_FW_PROFILE2_DOMAIN),
            NET_FW_RULE_DIR_IN, NET_FW_IP_PROTOCOL_TCP, "*"sv, "*"sv, NET_FW_ACTION_ALLOW, true});
    }
    catch (...) {
        // No reason not to run: e.g. where Windows' firewall service is turned off there is nowhere to make rules, and perhaps no need
        String exceptMsg = Characters::ToString (current_exception ()) +
                           " Without its firewall rules, some device discovery (e.g. SSDP Listen) may not work, nor other computers "
                           "open this one's web page."sv;
        if (auto errCode = GetAssociatedErrorCode (current_exception ()); errCode and *errCode == errc::permission_denied) {
            exceptMsg = exceptMsg + " Run it as administrator once to make them (the installed service always can)."sv;
        }
        Logger::sThe.Log (Logger::eWarning, "{}"_f, exceptMsg);
        cerr << "WARNING: " << exceptMsg << endl;
    }
#endif

    /*
     * Several components use interval timers, and this allows those modules to run (but have timer service started/shutdown in a controlled
     * fashion).
     */
    Execution::IntervalTimer::Manager::Activator intervalTimerMgrActivator;

    /*
     *  Create service handler instance.
     */
    Main m{make_shared<WTFAppServiceRep> (), serviceIntegrationRep};

    /*
     *  Run request.
     */
    try {
        if (options->Has (Main::CommandOptions::kStatus)) {
            cout << m.GetServiceStatusMessage ().AsUTF8<string> ();
            return EXIT_SUCCESS;
        }
        else if (options->Has (kHelp)) {
            ShowUsage_ (m);
            return EXIT_SUCCESS;
        }
        else if (options->Has (kVersion)) {
            cout << m.GetServiceDescription ().fPrettyName.AsNarrowSDKString () << ": "sv
                 << Characters::ToString (AppVersion::kVersion).AsNarrowSDKString () << endl;
            return EXIT_SUCCESS;
        }
        else {
            /*
             *  Run the commands, and capture/display exceptions
             */
            m.Run (*options);
        }
    }
    catch (const Execution::InvalidCommandLineArgument& e) {
        ShowUsage_ (m, e);
    }
    catch (...) {
        String exceptMsg = Characters::ToString (current_exception ());
        Logger::sThe.Log (Logger::eError, "{}"_f, exceptMsg);
        cerr << "FAILED: " << exceptMsg << endl;
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
