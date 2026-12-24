/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/Number.h"
#include "Stroika/Foundation/Characters/RegularExpression.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Mapping.h"
#include "Stroika/Foundation/Execution/Logger.h"
#include "Stroika/Foundation/Execution/Module.h"
#include "Stroika/Foundation/IO/FileSystem/FileInputStream.h"
#include "Stroika/Foundation/Streams/BinaryToText.h"

#include "GeoLocAndISPLookup.h"

#include "EthernetMACAddressOUIPrefixes.h"

using namespace std;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Streams;

using namespace WhyTheFuckIsMyNetworkSoSlow;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp;
using namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::Common;

// Comment this in to turn on aggressive noisy DbgTrace in this module
//#define USE_NOISY_TRACE_IN_THIS_MODULE_ 1

/*
 ********************************************************************************
 ******** BackendApp::Common::LookupEthernetMACAddressOUIFromPrefix *************
 ********************************************************************************
 */
optional<String> BackendApp::Common::LookupEthernetMACAddressOUIFromPrefix (const String& hardware)
{
    // case insensitive lookup, and cache mapping from config file
    static Mapping<String, String> sMap_ = [] () {
        // \note - In Debug builds - this load of the OSI-MAC-PREFIXES takes 30 seconds, and blocks whatever
        // calls it first. But it doesn't take long  in release builds (less than a second)
        Mapping<String, String> tmp;
        try {
            for (String line :
                 BinaryToText::Reader::New (IO::FileSystem::FileInputStream::New (GetEXEDir () / "data/OSI-MAC-PREFIXES.txt"sv)).ReadLines ()) {
                String macaddrprefix = line.SafeSubString (0, 6).ToLowerCase ();
                if (macaddrprefix.length () == 6) {
                    tmp.Add (macaddrprefix, line.SafeSubString (7).RTrim ());
                }
            }
        }
        catch (...) {
            Logger::sThe.Log (Logger::eError, "Error encountered reading OSI-MAC-PREFIXES: {}"_f, current_exception ());
        }
        return tmp;
    }();
    String token2Lookup = hardware.ReplaceAll (L"[\\-:]"_RegEx, "").SafeSubString (0, 6).ToLowerCase ();
    return sMap_.Lookup (token2Lookup);
}

/*
 ********************************************************************************
 ******** BackendApp::Common::IsLocallyAdministeredHardwareAddress **************
 ********************************************************************************
 */
bool BackendApp::Common::IsLocallyAdministeredHardwareAddress (const String& hardware)
{
    return Number::ParseQuietly<unsigned int> (hardware.SafeSubString (0, 2), {.fRadix = 16}).value_or (0) & 0x02;
}
