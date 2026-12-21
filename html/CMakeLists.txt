#
# The web UI (BuildWebApp.cmake), into WhyTheFuckIsMyNetworkSoSlow/html in the configuration's Builds directory, beside the
# service, which serves it - built again whenever its sources change. It needs node 22 or later and npm (quasar comes
# with npm i: @quasar/cli, in package.json).
#
set (html_ "${STROIKA_BUILDS_DIR}WhyTheFuckIsMyNetworkSoSlow/html")
find_program (STROIKA_NODE NAMES node)
find_program (STROIKA_NPM NAMES npm.cmd npm) # on Windows, npm.cmd (beside it, npm is a shell script)
# no web UI is an error, not a warning: the installers would ship the service without it
if (NOT STROIKA_NODE)
    message (FATAL_ERROR "html (WTF's web UI): no nodejs installed (22 or later) - once it is, run cmake --preset <configuration> again (each make build does)")
endif ()
execute_process (COMMAND "${STROIKA_NODE}" -v OUTPUT_VARIABLE nodeVersion_ OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
string (REGEX REPLACE "^v([0-9]+).*" "\\1" nodeMajor_ "${nodeVersion_}")
if (NOT nodeMajor_ MATCHES "^[0-9]+$" OR nodeMajor_ LESS 22)
    message (FATAL_ERROR "html (WTF's web UI): nodejs is older than 22 (${STROIKA_NODE}: ${nodeVersion_})")
endif ()
if (NOT STROIKA_NPM)
    message (FATAL_ERROR "html (WTF's web UI): no npm installed")
endif ()

# its sources - those BuildWebApp.cmake copies - and where it builds them: short, for npm's node_modules on Windows
file (GLOB_RECURSE sources_ CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*" "${CMAKE_CURRENT_SOURCE_DIR}/public/*")
file (GLOB topFiles_ CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/.env*" "${CMAKE_CURRENT_SOURCE_DIR}/*.js" "${CMAKE_CURRENT_SOURCE_DIR}/*.ts"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.mjs" "${CMAKE_CURRENT_SOURCE_DIR}/*.json" "${CMAKE_CURRENT_SOURCE_DIR}/*.html" "${CMAKE_CURRENT_SOURCE_DIR}/.prettierrc")
# and their list, written only when it changes: a source deleted leaves only files no newer than the last build, so the
# web UI rebuilds for it only by depending on this list too
string (JOIN "\n" sourceList_ ${sources_} ${topFiles_})
set (sourceListFile_ "${CMAKE_CURRENT_BINARY_DIR}/web-app-sources.txt")
file (CONFIGURE OUTPUT "${sourceListFile_}" CONTENT "${sourceList_}\n" @ONLY)
set (workDir_ "${CMAKE_CURRENT_BINARY_DIR}/npm") # its own: BuildWebApp.cmake deletes it
set (stamp_ "${CMAKE_CURRENT_BINARY_DIR}/web-app.stamp")
# the logs' directory as the COMMENT shows it: relative to the source root unless it is outside it
file (RELATIVE_PATH workDirShown_ "${CMAKE_SOURCE_DIR}" "${workDir_}")
if (workDirShown_ MATCHES "^[.][.]")
    set (workDirShown_ "${workDir_}")
endif ()
add_custom_command (
    OUTPUT "${stamp_}"
    COMMAND "${CMAKE_COMMAND}" "-DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}" "-DWORK_DIR=${workDir_}" "-DHTML_DIR=${html_}"
            "-DNPM=${STROIKA_NPM}" "-DNODE=${STROIKA_NODE}" -P "${CMAKE_CURRENT_SOURCE_DIR}/BuildWebApp.cmake"
    COMMAND "${CMAKE_COMMAND}" -E touch "${stamp_}"
    DEPENDS ${sources_} ${topFiles_} "${sourceListFile_}" "${CMAKE_CURRENT_SOURCE_DIR}/BuildWebApp.cmake"
    COMMENT "Building WTF's web UI - npm i, npm run typecheck, npm run build (logs in ${workDirShown_})"
    VERBATIM
)
add_custom_target (WhyTheFuckIsMyNetworkSoSlow-html ALL DEPENDS "${stamp_}")
