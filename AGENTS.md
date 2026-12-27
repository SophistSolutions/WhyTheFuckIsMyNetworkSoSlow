# AGENTS.md

This file provides guidance to agents (and people) working in this repository.

@ThirdPartyComponents/Stroika/StroikaRoot/AGENTS.md

WTF is an application built on Stroika (scaffolded with Stroika's `Skel`). Stroika's AGENTS.md, imported above, applies
here - agents that do not follow `@` imports: read `ThirdPartyComponents/Stroika/StroikaRoot/AGENTS.md` first. Its build
system, C++ conventions, Commits, Issues and "Working with LGP" sections are WTF's too. These parts of it do not apply:
the regression tests (`Tests/NN`, `run-tests` - WTF has no automated tests), its CI matrix and supported-platforms
tables, its release milestones (`3.0dNN`), `UPGRADE NOTE:`s in commit messages (nothing is built on WTF), and its
"Downstream projects" list. Where the two files disagree, this one wins.

## What this is

"Why The Fuck Is My Network So Slow" (WTF): a service that finds the networks and devices it can see, keeps their
history in a local database, and serves a web UI and a JSON API about them (`http://<host>/`, `http://<host>/api`). It
installs as a Windows service or a systemd unit. Version in `APP_VERSION`; branches `v1-Dev` (work) and `v1-Release`. Where
the README and the code disagree, trust the code. Each running copy is a **WTF agent** (LGP, 2026-12-25) - in the UI and
docs always with the "WTF", as "agent" alone reads as an AI agent. A text about what one sees names its machine
("measured from Medusa"), never "here".

**Platforms** (LGP, 2026-10-21): on Linux, keep building for the older Ubuntu LTS releases as well as the newest - that
is platform support, the reach of the .deb - each built with that distro's default g++ (and ARM cross g++), naming a
version only when one is needed, a compiler bug say (LGP, 2026-10-23). On Windows, target the newest Visual Studio only
(VS2k26): WTF is an application, not a library.

## Layout

- `Backend/Sources/` - the service: one executable, `WhyTheFuckIsMyNetworkSoSlow-Backend`, in namespace
  `WhyTheFuckIsMyNetworkSoSlow::BackendApp`. Each module is a singleton (`sThe`) made live by an `Activator`;
  `Service.cpp`'s `MainLoop` constructs them in dependency order, and their destruction shuts them down in reverse.
  - `Main.cpp`, `Service.cpp` - command line, logging, the service framework (`Frameworks::Service`), and on Windows
    the firewall rules SSDP listening and the web page need.
  - `Common/` - `AppConfiguration` (the `AppSettings` options file), `DB` (the one database connection: a LocalDocumentDB
    JSON directory or file, or SQLite), `BLOBMgr` (device icons and other fetched files, kept in the database), the
    MAC-prefix and GEO/ISP lookups, `OperationalStatistics`.
  - `Discovery/` - what is on the network now: `NetworkInterfaces`, `Networks` (made from the interfaces), `Devices`
    (SSDP, this machine, ARP neighbors, a random walk of the subnet, rescans of known devices), `PortScanner`, and
    `Measurements` (every 5 minutes, a burst of probes to each network's gateways, the ISP's first router and public
    hosts; every 10 seconds, Wi-Fi and traffic counters read from the OS). IDs here last only as long as the process.
  - `IntegratedModel/` - the rollup layer: merges discovery with the stored history into the Devices, Networks and
    NetworkInterfaces the API returns, with IDs that persist, steered by user settings (names, tags, notes, aggregation
    rules); and judges how each network does, from its measurements and the events the user adds. `Private_/DBAccess` does
    all database I/O; a background thread stores snapshots every 30 seconds, and Discovery's measurements as day documents.
  - `WebServices/` - `Model.h` (the data model), `IWSAPI`/`WSImpl` (the API), `WebServer` (routes: `/api/v1/...`,
    `/config.json`, and the html files).
- `html/` - the web UI: Vue 3, Quasar (app-vite), pinia, TypeScript; charts with ECharts (`src/components/EChart.vue`,
  which imports only the parts used), icons drawn as SVG from `src/boot/icons.ts` (there are no icon fonts, so a new icon goes
  in its list). `src/proxy/API.ts` calls the API; `src/models/` mirrors `Model.h`.
- `Installers/` - .deb and .rpm (each with a systemd unit), and the WiX .msi. `Installers/Docker/` makes a Docker image
  for Linux from the Release .deb; CI publishes it (`:dev` from `v1-Dev`, `:<VERSION>` from `v1-Release`).
- `ThirdPartyComponents/` - Stroika (git submodule, at `StroikaRoot`) and `EthernetMACAddressOUIPrefixes` (nmap's
  mac-prefixes file, downloaded by the build). `Stroika/Patches/<Stroika version>/` - fixes WTF carries until a Stroika
  release has them (a v3-Dev commit, say), which make applies to StroikaRoot (so `git status` shows the submodule ` m`),
  and `make distclean` removes.
- `DockerBuildContainers/` - WTF's build images (built on Stroika's), published as
  `sophistsolutionsinc/whythefuckismynetworksoslow-*:v1` by the `build-Dev-Docker-Containers` workflow (run by hand).
- `.github/workflows/build-N-test.yml` - CI on every push: builds on Ubuntu 22.04, 24.04 and 26.04, macOS and
  Windows, and keeps the .deb and .msi installers; it runs nothing, but checks and publishes the Docker image. As in
  Stroika, `v1-Dev` runs only the matrix entries marked `"always"`.
- `Workspaces/` - the VS Code workspace. Visual Studio opens the folder (File > Open > Folder), with a CMake preset per
  configuration once `make apply-configurations` has written them; make builds.
- `Documentation/Design.md` - where the data model is headed (snapshots, identity, aging, measurements, peers), and the
  migration to it: read it before changing what Discovery stores or how the rollup identifies things.
- `Documentation/Getting-Started.md` - for people trying WTF: installing it (.msi, Docker, .deb), and what they will see.
  Keep it short enough to read at a glance (LGP, 2026-12-27): the details - settings, https, logs, upgrading,
  uninstalling - are in `Documentation/Reference.md`.
- `Release-Notes.md` - WTF's release notes; `ReleaseScript.md` - how to make a release. `TODO.txt` - LGP's long-range
  notes and ideas. `TODO.md` - short-term.

## Model.h is a contract

`WebServices/Model.h`'s types are both the API's JSON and the documents stored in the database. So renaming a mapper's
field name (`"platformInterfaceID"`, `"aggregatesReversibly"`, ...) breaks the UI and every existing database. The
rollups' anchors (`IntegratedModel/Private_/DBAccess.h`) are stored too: changing an identity's fields, or what the
Matching rules compare, can regroup things under new IDs, orphaning the user settings stored under the old ones. Agree a
migration first.

## Build

Stroika's build section applies. The WTF-specific parts:
- One build root, `IntermediateFiles/`, made once in each checkout by
  `ThirdPartyComponents/Stroika/StroikaRoot/Build/Scripts/MakeBuildRoot` (`make` prints that command where there is
  none): Stroika and WTF build into the same `Builds/<CONFIG>/`, and the configurations are in
  `IntermediateFiles/ConfigurationFiles/`. In makefiles, `$(StroikaBuildsRoot)` and `$(StroikaIntermediateFilesRoot)`.
- Building the third-party components needs Conan 2 (`conan` on the PATH; WTF's build images have it). Each is built once
  per configuration per machine, and kept in Conan's cache.
- `make default-configurations` makes WTF's list, from the top-level `Makefile`: Debug and Release everywhere;
  Release-Logging (Release with a trace file) on Linux and Windows; x86/x86_64 variants and Profile on Windows;
  raspberrypi-* where the cross compiler is installed. Then `make CONFIGURATION=Debug all -j8`. `make all` alone builds
  every default configuration - slow.
- For one configuration, `make all` builds the Stroika libraries (with CMake, which rebuilds what a changed source or
  header affects), the OUI file, then with CMake (`CMakeLists.txt`, by the configuration's preset in
  `CMakeUserPresets.json`, which applying it writes; built in `IntermediateFiles/<CONFIG>/CMake/App/`) `Backend` and
  `html` - built again whenever one of its sources changes: `npm i`, `npm run typecheck` (vue-tsc: a type error fails the
  build) and `npm run build`, in `IntermediateFiles/<CONFIG>/CMake/App/html/npm/`, each logged there - and whatever
  installers the host can make. The web UI needs node 22 or later, and npm.
- Output: `Builds/<CONFIG>/WhyTheFuckIsMyNetworkSoSlow/` - the executable, `html/`, `data/OSI-MAC-PREFIXES.txt`, the
  installers.
- CMake tracks header dependencies: a header edit rebuilds what includes it, in WTF as in Stroika. A top-level
  `make CONFIGURATION=X clean` starts the service's and the web UI's build afresh, and redoes the OUI download. After
  moving the Stroika submodule, see "Upgrading Stroika".
- Formatting: `make format-code` (Backend, with Stroika's clang-format rules); in `html/`, `npm run lint` and
  `npm run format`.
- `html/.env` is local (untracked), and the build copies it in: a `VUE_APP_ROOT_API` there is baked into the built UI,
  and overrides what the backend's `/config.json` says. Keep it unset for a build that is installed anywhere.

## Run and check

- `Builds/<CONFIG>/WhyTheFuckIsMyNetworkSoSlow/WhyTheFuckIsMyNetworkSoSlow-Backend --run-directly` runs it in the
  foreground (`--help` lists the service commands). UI and API share the ports: http's, `WebServerPort` in `AppSettings`
  (default 80 - on Linux that needs root, unless it is set above 1024; on Windows any user can listen on it, and
  without admin only the startup's firewall-rule setup fails, with a warning), and https's, by default 363 above it (443,
  or 8443 for 8080). WTF runs as long as either works; the Settings page and the log say what is wrong with the other.
- https' certificate: the one `HTTPS` in `AppSettings` names, or `https-cert.pem` and `https-key.pem` in the data directory,
  or else one WTF makes and keeps there, `https-self-signed.pem` (`WebServices/HTTPSCertificate.h`; `curl` needs `-k`).
- Its state is in `C:\ProgramData\WhyTheFuckIsMyNetworkSoSlow\` or `/var/opt/WhyTheFuckIsMyNetworkSoSlow/`:
  `AppSettings.json`, and the database (by default the SQLite file `db-sqlite-v6.db`; an AppSettings naming an earlier
  default, the directories `db-localDBDir-v1` to `-v5`, moves to it - `kEarlierDefaultDBRoots_` in Common/DB.cpp). Until
  the database has loaded, the API answers 503. A SQLite database is in WAL mode: while WTF runs, recent writes are in
  the `-wal` file beside it, so copy it with WTF stopped (a clean stop folds that file in), or with
  `sqlite3 db-sqlite-v6.db ".backup copy.db"`. `--data-dir DIR` puts all of that in DIR instead: so a second instance (old code against new, say) can run
  beside the first, with its own `AppSettings.json` - set its `WebServerPort` there.
- Three kinds of settings. `AppSettings.json` holds what WTF needs before it opens its database, and what must agree with
  things outside it (the ports): edited by hand, read at startup, shown read-only by the Settings page
  (`/api/v1/settings/instance`). The rest - what to measure, and how often - is one document in the database, edited by
  that page (`GET`/`PUT /api/v1/settings`). And how each page was last viewed - the left panel, a list's columns, sort
  and filters - is kept in the browser's localStorage (`html/src/utils/ViewOptions.ts`).
- There are no automated tests. A check is the build (with its warnings, as in Stroika), then a run: `curl` `/api/v1/about`,
  `/api/v1/healthcheck`, `/api/v1/devices?recurse=true`, `/api/v1/networks?recurse=true` and
  `/api/v1/network-interfaces?recurse=true`, and the UI's Devices and Networks pages. Discovery needs a real network
  and a few minutes. Say what you checked, and what you could not.
- Logs go to syslog or the Windows event log (`Logging` in `AppSettings`). DbgTrace goes to a trace file in Debug and
  Release-Logging builds; its name is logged at startup.

## Upgrading Stroika

Between Stroika releases the submodule tracks Stroika's `v3-Dev`. To upgrade:
1. `git status` - note what is local, the submodule pointer especially.
2. Move the submodule, from WTF's root: `make latest-submodules STROIKA_COMMIT=v3-Dev` (it removes WTF's patches, then
   a checkout and pull in StroikaRoot; `STROIKA_COMMIT=<tag>` for a release). Then delete
   `ThirdPartyComponents/Stroika/Patches/<the old version>/`, once the new Stroika has each fix its patches name - the
   build warns of a directory for another version, and of a patch already in Stroika.
3. Read Stroika's `Release-Notes.md`, "Upgrade Notes (X to Y)", for every release passed (`git describe` in the
   submodule, before and after). For each note, search WTF (excluding `ThirdPartyComponents/`); and compare WTF's
   Skel-derived files - the top `Makefile`, `Workspaces/`, `Installers/Makefile`, `html/` - with Stroika's
   `Build/Shared/Skel-Templates/`; and `html/CMakeLists.txt` and `html/BuildWebApp.cmake` with
   `Samples/HTMLUI/QuasarBasedHTMLApp/`'s, which Skel's HTMLUI template copies.
4. Check each Stroika issue WTF cites - a workaround, or work waiting on a fix:
   `git grep -n -E 'Stroika/issues/[0-9]+|Stroika #[0-9]+' -- ':!ThirdPartyComponents'` (TODO.md too; so cite one in
   either form). One closed is fixed in its milestone's release - on `v3-Dev`, as soon as it closes: remove the
   workaround, or do what waited on it.
5. Rebuild from clean - `make distclean`, then `make all CONFIGURATION=Debug` (it makes the default configurations
   again): with `QUICK_BUILD=1` and no header dependencies, an incremental build compiles WTF against the new headers
   and links the old libraries.
6. Fix the errors, and the deprecation warnings too: deprecated Stroika names go away at v3.0a1.
7. Build Debug and Release, with MSVC and g++ at least; run and check as above.
8. WTF's build images (`DockerBuildContainers/`, which CI builds in) are on Stroika's images of the release the
   submodule is, or follows - its Makefile's `STROIKA_BUILD_IMAGE_TAG` (3.0d26x -> 3.0d25). If an upgrade note since
   that release says Stroika's docker images changed (on `v3-Dev`, in its commit messages:
   `git log --grep='UPGRADE NOTE' <tag>..`), set it to `v3` until the next release. When the tag changes, rebuild WTF's
   images: the `build-Dev-Docker-Containers` workflow.
9. Report every change WTF needed that the upgrade notes do not mention, and every note that was wrong or unclear, so
   Stroika's Release-Notes can be fixed.
10. The commit's headline names the Stroika version. (WTF's `Release-Notes.md` is written at release, not per commit.)
