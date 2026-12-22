/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _WhyTheFuckIsMyNetworkSoSlow_BackendApp_WebServices_HTTPSCertificate_h_
#define _WhyTheFuckIsMyNetworkSoSlow_BackendApp_WebServices_HTTPSCertificate_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

#include <filesystem>
#include <optional>

#include "Stroika/Foundation/Cryptography/SSL/ServerContext.h"
#include "Stroika/Foundation/Time/DateTime.h"

/**
 *
 */

namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::WebServices {

    using namespace std;
    using namespace Stroika::Foundation;

    /**
     *  \brief The certificate the web server answers https with, and its private key
     */
    struct HTTPSCertificate {
        Cryptography::SSL::ServerContext::Options fTLS;  ///< \brief the key, the certificate, and the certificate's chain
        optional<filesystem::path>                fFile; ///< \brief where the certificate is; missing for one WTF made but could not save
        bool                                      fMadeByWTF{false};
        Time::DateTime                            fExpires;

        /**
         *  \brief Find the certificate - or make one, if there is none
         *
         *  It is the first there is of:
         *      o   the files AppSettings' HTTPS names (CertificateFile, PrivateKeyFile)
         *      o   https-cert.pem and https-key.pem in the data directory
         *      o   https-self-signed.pem in the data directory: one WTF made at an earlier start, unless it expires soon
         *      o   a new one, signed by itself, saved there
         *
         *  Browsers warn about one WTF made, since no authority they trust signed it: the connection is encrypted, but nothing proves
         *  that the far end is this WTF. It is kept, so that a browser told once to accept it need not be told again.
         *
         *  \note Throws if there are files of the first or second kind, but they cannot be used: whoever put them there wants to hear
         *        of that, not to find another certificate in their place.
         */
        static HTTPSCertificate Get ();
    };

}

#endif /*_WhyTheFuckIsMyNetworkSoSlow_BackendApp_WebServices_HTTPSCertificate_h_*/
