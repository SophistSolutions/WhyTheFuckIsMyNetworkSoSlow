#
# The service, WhyTheFuckIsMyNetworkSoSlow-Backend, from Sources/, in WhyTheFuckIsMyNetworkSoSlow/ in the configuration's
# Builds directory - with its version (from APP_VERSION) as AppVersion.h, and beside it data/OSI-MAC-PREFIXES.txt, the file
# ThirdPartyComponents/EthernetMACAddressOUIPrefixes downloads
#
set (target_ WhyTheFuckIsMyNetworkSoSlow-Backend)
set (outputDir_ "${STROIKA_BUILDS_DIR}WhyTheFuckIsMyNetworkSoSlow")

StroikaMakeVersionFile ("${PROJECT_SOURCE_DIR}/APP_VERSION" "${CMAKE_CURRENT_BINARY_DIR}/AppVersion.h")
add_executable (${target_}
    Sources/Main.cpp
    Sources/Service.cpp
    Sources/Common/AppConfiguration.cpp
    Sources/Common/BLOBMgr.cpp
    Sources/Common/DB.cpp
    Sources/Common/EthernetMACAddressOUIPrefixes.cpp
    Sources/Common/GeoLocAndISPLookup.cpp
    Sources/Common/GeoLocation.cpp
    Sources/Common/InternetServiceProvider.cpp
    Sources/Common/OperationalStatistics.cpp
    Sources/Discovery/Devices.cpp
    Sources/Discovery/Measurements.cpp
    Sources/Discovery/NetworkInterfaces.cpp
    Sources/Discovery/Networks.cpp
    Sources/Discovery/PortScanner.cpp
    Sources/IntegratedModel/Mgr.cpp
    Sources/IntegratedModel/Private_/DBAccess.cpp
    Sources/IntegratedModel/Private_/FromDiscovery.cpp
    Sources/IntegratedModel/Private_/RolledUpDevices.cpp
    Sources/IntegratedModel/Private_/RolledUpNetworkInterfaces.cpp
    Sources/IntegratedModel/Private_/RolledUpNetworks.cpp
    Sources/WebServices/HTTPSCertificate.cpp
    Sources/WebServices/IWSAPI.cpp
    Sources/WebServices/Model.cpp
    Sources/WebServices/WebServer.cpp
    Sources/WebServices/WSImpl.cpp
)
target_include_directories (${target_} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries (${target_} PRIVATE Stroika::Frameworks)
# (a generator expression, though empty, keeps a Visual Studio generator from adding a directory for the build type)
set_target_properties (${target_} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${outputDir_}$<0:>")
StroikaCopyFilesToExeDir (${target_})

# data/OSI-MAC-PREFIXES.txt, checked at each build: ThirdPartyComponents' make downloads it again after a clean
add_custom_target (${target_}-data ALL
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${outputDir_}/data"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${STROIKA_BUILDS_DIR}ThirdPartyComponents/share/OSI-MAC-PREFIXES.txt" "${outputDir_}/data/"
    VERBATIM
)
