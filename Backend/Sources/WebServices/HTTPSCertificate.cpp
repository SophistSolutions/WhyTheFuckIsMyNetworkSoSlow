/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#if qStroika_Platform_Windows
#include <windows.h>

#include <sddl.h>
#endif

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Common/SystemConfiguration.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Cryptography/PKI/Certificate.h"
#include "Stroika/Foundation/Cryptography/PKI/PEMFile.h"
#include "Stroika/Foundation/Cryptography/PKI/PrivateKey.h"
#include "Stroika/Foundation/Cryptography/Providers/OpenSSL/Certificate.h"
#include "Stroika/Foundation/Cryptography/Providers/OpenSSL/PrivateKey.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Execution/Finally.h"
#include "Stroika/Foundation/Execution/Logger.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/IO/FileSystem/FileOutputStream.h"
#include "Stroika/Foundation/IO/FileSystem/ThroughTmpFileWriter.h"
#if qStroika_Platform_Windows
#include "Stroika/Foundation/Execution/Platform/Windows/Exception.h"
#endif

#include "../Common/AppConfiguration.h"

#include "HTTPSCertificate.h"

using namespace std;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Cryptography::PKI;
using namespace Stroika::Foundation::Execution;

namespace OpenSSL = Stroika::Foundation::Cryptography::Providers::OpenSSL;

using Stroika::Foundation::Time::DateTime;
using Stroika::Foundation::Time::Duration;

using namespace WhyTheFuckIsMyNetworkSoSlow;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices;

using WhyTheFuckIsMyNetworkSoSlow::BackendApp::Common::AppConfigurationType;
using WhyTheFuckIsMyNetworkSoSlow::BackendApp::Common::gAppConfiguration;
using WhyTheFuckIsMyNetworkSoSlow::BackendApp::Common::GetDataDirectory;

namespace {
    // All in the data directory
    const filesystem::path kDefaultCertificateFile_{"https-cert.pem"};
    const filesystem::path kDefaultPrivateKeyFile_{"https-key.pem"};
    const filesystem::path kSelfSignedFile_{"https-self-signed.pem"}; // certificate and key

    // A new certificate is one more browser warning for each user to accept, so WTF makes them last - and replaces one only at a
    // start, so well before it expires
    const Duration kSelfSignedValidFor_{"P2Y"sv};
    const Duration kReplaceSelfSignedBeforeExpires_{"P90D"sv};
}

namespace {
    // The certificate (with its chain, which follows it) and the private key, wherever in files each is
    HTTPSCertificate ReadCertificate_ (const Sequence<filesystem::path>& files)
    {
        Sequence<Certificate::Ptr> certificates;
        PrivateKey::Ptr            key;
        filesystem::path           certificateFile;
        for (const filesystem::path& f : files) {
            PEMFile::Ptr pem = PEMFile::New (f);
            if (certificates.empty ()) {
                certificates    = Sequence<Certificate::Ptr>{pem.GetByType<Certificate::Ptr> ()};
                certificateFile = f;
            }
            if (key == nullptr) {
                key = pem.GetByType<PrivateKey::Ptr> ().FirstValue (nullptr);
            }
        }
        if (certificates.empty ()) {
            Throw (Exception<>{"no certificate (in PEM format) in {}"_f(files)});
        }
        if (key == nullptr) {
            Throw (Exception<>{"no private key (in PEM format, and without a password) in {}"_f(files)});
        }
#if qStroika_HasComponent_OpenSSL
        // Stroika's SSL::ServerContext (as of v3.0d26) refuses a wrong key of the certificate's type, but not one of another type
        // (e.g. EC, for an RSA certificate): it would listen, and every connection would fail
        if (::X509_check_private_key (OpenSSL::Certificate::Ptr{certificates[0]}.Get_X509 (), OpenSSL::PrivateKey::Ptr{key}.Get_EVP_PKEY ()) != 1) {
            Throw (Exception<>{"the private key is not the certificate's (the server's own must be the first certificate), in {}"_f(files)});
        }
#endif
        return HTTPSCertificate{.fTLS     = {.fCertificate      = make_tuple (key, certificates[0]),
                                             .fCertificateChain = Sequence<Certificate::Ptr>{certificates.Skip (1)}},
                                .fFile    = certificateFile,
                                .fExpires = certificates[0].GetValidDates ().GetUpperBound ()};
    }
}

namespace {
    // Let only this file's owner - and on Windows, the system and administrators - read it
    void RestrictToOwner_ (const filesystem::path& file)
    {
#if qStroika_Platform_Windows
        // P: nothing inherited from the directory, which under C:\ProgramData all users can read; SY: the system; BA:
        // administrators; OW: the owner; FA: full access
        PSECURITY_DESCRIPTOR sd{};
        Execution::Platform::Windows::ThrowIfZeroGetLastError (
            ::ConvertStringSecurityDescriptorToSecurityDescriptorW (L"D:P(A;;FA;;;SY)(A;;FA;;;BA)(A;;FA;;;OW)", SDDL_REVISION_1, &sd, nullptr));
        [[maybe_unused]] auto&& cleanup = Finally ([&] () noexcept { ::LocalFree (sd); });
        Execution::Platform::Windows::ThrowIfZeroGetLastError (::SetFileSecurityW (file.c_str (), DACL_SECURITY_INFORMATION, sd));
#else
        filesystem::permissions (file, filesystem::perms::owner_read | filesystem::perms::owner_write);
#endif
    }

    HTTPSCertificate MakeSelfSignedCertificate_ (const filesystem::path& saveTo)
    {
        const DateTime now = DateTime::NowUTC ();
        /*
         *  The time is in the name because the serial number is always 1 (as of Stroika v3.0d26): Firefox refuses, with no way past, a
         *  second certificate that has the same issuer and serial number as one it knows. A name's fields hold up to 64 characters.
         */
        auto [key, certificate] = Certificate::New (Certificate::SelfSignedCertParams{
            .fValidDates = Traversal::Range<DateTime>{now - Duration{"P1D"sv}, now + kSelfSignedValidFor_, Traversal::eFullyClosed}, // from a day ago: clocks differ
            .fSubject = {.fOrganization = "WhyTheFuckIsMyNetworkSoSlow, {}"_f(now.Format (DateTime::kRFC1123Format)),
                         .fCommonName   = GetSystemConfiguration_ComputerNames ().fHostname.SafeSubString (0, 64)}});
        HTTPSCertificate result{.fTLS       = {.fCertificate = make_tuple (key, certificate)},
                                .fMadeByWTF = true,
                                .fExpires   = certificate.GetValidDates ().GetUpperBound ()};
        try {
            IO::FileSystem::ThroughTmpFileWriter tmpFile{saveTo};
            RestrictToOwner_ (tmpFile.GetFilePath ()); // while it is still empty
            auto out = IO::FileSystem::FileOutputStream::New (tmpFile.GetFilePath ());
            out.Write (PEMFile::New (Sequence<PEMFile::EntryType>{certificate, key}).GetData ());
            out.Close ();
            tmpFile.Commit ();
            result.fFile = saveTo;
            Logger::sThe.Log (Logger::eInfo, "Made a certificate for https, and saved it in {}"_f, saveTo);
        }
        catch (const Thread::AbortException&) {
            ReThrow ();
        }
        catch (...) {
            Logger::sThe.Log (Logger::eWarning, "Could not save the certificate made for https, so the next start will make another: {}"_f,
                              current_exception ());
        }
        return result;
    }
}

/*
 ********************************************************************************
 **************************** WebServices::HTTPSCertificate *********************
 ********************************************************************************
 */
HTTPSCertificate HTTPSCertificate::Get ()
{
    // the file AppSettings names, or else the default one, if it is there (a relative path is in the data directory)
    auto fileFor = [] (const optional<filesystem::path>& named, const filesystem::path& byDefault) -> optional<filesystem::path> {
        if (named) {
            return GetDataDirectory () / *named;
        }
        filesystem::path f = GetDataDirectory () / byDefault;
        return filesystem::exists (f) ? f : optional<filesystem::path>{};
    };
    const AppConfigurationType::HTTPS settings = gAppConfiguration.Get ().fHTTPS.value_or (AppConfigurationType::HTTPS{});
    Sequence<filesystem::path>        files;
    if (auto f = fileFor (settings.CertificateFile, kDefaultCertificateFile_)) {
        files += *f;
    }
    if (auto f = fileFor (settings.PrivateKeyFile, kDefaultPrivateKeyFile_)) {
        files += *f;
    }
    if (not files.empty ()) {
        HTTPSCertificate result = ReadCertificate_ (files);
        if (result.fExpires < DateTime::Now ()) {
            Logger::sThe.Log (Logger::eWarning, "The certificate for https, {}, expired on {}: browsers will refuse it"_f, *result.fFile,
                              result.fExpires);
        }
        return result;
    }

    const filesystem::path selfSignedFile = GetDataDirectory () / kSelfSignedFile_;
    if (filesystem::exists (selfSignedFile)) {
        try {
            HTTPSCertificate result = ReadCertificate_ ({selfSignedFile});
            result.fMadeByWTF       = true;
            if (DateTime::Now () + kReplaceSelfSignedBeforeExpires_ < result.fExpires) {
                return result;
            }
        }
        catch (const Thread::AbortException&) {
            ReThrow ();
        }
        catch (...) {
            Logger::sThe.Log (Logger::eWarning, "Could not read the certificate WTF made for https, so making another: {}"_f, current_exception ());
        }
    }
    return MakeSelfSignedCertificate_ (selfSignedFile);
}
