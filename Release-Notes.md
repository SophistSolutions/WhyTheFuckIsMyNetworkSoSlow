# WhyTheFuckIsMyNetworkSoSlow Release Notes

## About

High level summary of changes in WhyTheFuckIsMyNetworkSoSlow.

## History

### 1.0d22 {2026-12-27}

#### TLDR
- **Upgrading from 1.0d21 (or 1.0d20) starts a new, empty database** (`db-sqlite-v6.db`): what WTF stores about devices
  and networks has changed. The names, tags and notes you gave them stay in the old one (left on disk, unused). The same
  goes for a database you named yourself: WTF keeps using that file, but not what the earlier version stored in it
- **WTF now measures your network, not just maps it**: every 5 minutes it pings your router, your ISP's first router and
  a few well-known internet hosts, and times DNS lookups; and it reads this computer's Wi-Fi signal and traffic
- **The home page says in a sentence how your network is doing, and where any trouble starts**: the wired network and the
  way out to the internet, then the Wi-Fi on top of it - each judged by what is usual there, and by the pings it loses,
  with a green, yellow and red strip of its last 24 hours
- New: a Measurements page - charts of all of that, for today or the last 7 days, for everything together or each device
- New: watch a device (e.g. a Wi-Fi access point), to have it pinged and judged too
- New: add an event, e.g. "New router": the strips and graphs mark it, so you can see whether things got better after it
- New: a Settings page - what to measure, and how often
- Devices: phones and tablets are shown as such, with Apple and Android logos; WTF guesses whether each device is wired
  or on Wi-Fi, and says how sure it is; docker containers and the like are hidden unless you ask for them
- Device and network pages have tabs, with each one's measurements and history
- WTF answers https too, with a certificate it makes itself unless you give it one
- Windows: WTF's page opens by itself after the install, and is in the Start menu; other computers on a Private network
  can open it with no firewall rule to add by hand; Event Viewer shows WTF's messages plainly
- Stability: WTF could crash soon after a device's address changed, and its pages could wait for minutes when the
  internet was down - both fixed
- WTF's pages open faster, most of all from far away
- Use Stroika 3.0d26
- Known: a phone or laptop with a private (randomized) Wi-Fi address still shows up as a new device whenever that
  address changes
- Known: where your router gives one address two names, WTF shows whichever it hears first
  (https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/115)

#### Change-Details

- Backend
  - Measurements (new): stored as one document per day
    - Every 5 minutes (a setting), a burst of 20 pings to each network's routers - over each link, wired and Wi-Fi,
      where the computer has several - the ISP's first router, three public hosts, and the devices you watch; and DNS
      lookups of known and made-up names
    - Every 10 seconds, the Wi-Fi's signal and speed, each interface's traffic, errors and drops, and TCP retransmits
    - Public hosts: WTF chooses three that answer well from a list of ten - when it starts, when the network changes,
      and once a day; or name your own, instead or as well
    - A network's health is judged by the backend: each hop by its speed, against that of its best hours of the last two
      weeks, and apart from that by the pings it loses. A network's first day is not called slow for being far from
      everything
    - Events (new): what you say happened, and when; one can have what is usual learned again from then on
    - New in the API: `/api/v1/measurements`, `/api/v1/events`, `/api/v1/settings` (GET and PUT), and measurements, history and
      health for each device and network
  - Database
    - A new default database, the SQLite file `db-sqlite-v6.db`; an AppSettings.json naming an earlier version's default
      (`db-localDBDir-v1` to `-v5`) moves to it, with a warning. While WTF runs, recent changes are in the `-wal` file
      beside it: copy the database with WTF stopped
    - `--data-dir DIR` keeps the settings and the database in DIR, so two copies of WTF can run on one computer
      (https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/108)
  - Rollups (IntegratedModel): see [Design.md](Documentation/Design.md)
    - What Discovery sees is stored as snapshots, and the IDs of devices and networks as anchors, apart from what the
      user set - empty devices and networks are no longer listed
      (https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/90)
    - Networks and interfaces are matched by what they are, not by a hash: a failed lookup of the internet address,
      docker or Tailscale restarting, or Windows making a Hyper-V adapter again no longer makes a new network
    - Two devices with different MACs are no longer taken for one because they share an IP
    - An edit shows in the next GET (https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/89), and
      other requests no longer wait while it is worked in
    - Requests that wait for the same list share the work of making it, where each did it all again - which could take
      minutes in a Debug build (https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/99)
    - WTF could crash soon after a device's key changed (e.g. a new IP)
    - A Linux host's list of interfaces no longer grows by one for each docker container started
      (https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/94)
  - Discovery
    - A device goes by its current DNS name, not the first one it ever had; the others are its aliases
    - WTF's pages no longer wait, for minutes, for a website that does not answer when asked for this network's internet
      address
    - A device that left without saying goodbye is last seen when it was last heard, not when its announcement expires
    - Probes no longer need root on Linux and macOS
  - Web server
    - https, on port 443, or 363 above WebServerPort where that is changed; `HTTPS` in AppSettings.json sets the port
      and the certificate, or turns it off. WTF runs as long as either http or https works, and the Settings page says
      what is wrong with the other
  - An unknown command-line option is an error, where it was ignored
- HTMLUI
  - New home, Measurements and Settings pages; tabs on the device, network and interface pages
  - The home page's Page options say what it shows first; each page opens as you last left it, in that browser
  - The Devices and Networks pages' filters open from a button in the header
    (https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/41), and host-internal devices and networks
    (e.g. docker's) are hidden by default (https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/110)
  - A device's Connection can be set by hand, where WTF guesses it wrong; Inspect, once Rescan, also pings it for a
    surer guess
  - Each running copy is called a WTF agent, and texts name the computer that measured
  - Pages open faster: the Devices and Networks pages make one request for all the devices, not one for each; there are no
    icon fonts to download; and the code comes in a few files, the other pages' in the background
  - On a phone, or in a narrow window, the Devices and Networks lists show the columns that fit, the name first; no page
    scrolls sideways
  - Tooltips are wrapped, and easier to read (https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/37)
  - A page left open says when WTF stopped answering, and reloads itself once WTF is upgraded
- Installers
  - Windows: WTF's page opens once it is installed, and is in the Start menu
    (https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/106); WTF allows its page through Windows
    Firewall, on Private and Domain networks
    (https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/104); its events in Event Viewer show just
    their text (https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/105); WTF starts, and its .msi
    installs, where the firewall service is turned off
  - .deb and .rpm: need `ca-certificates`
- Build, CI
  - Stroika 3.0d25 -> 3.0d26: WTF builds with CMake, as Stroika does (make still starts it), in a build root,
    `IntermediateFiles/`; Conan 2 builds the third-party components; Visual Studio opens the folder
  - Two patches are carried until Stroika 3.0d27: Console and OpenInDefaultApplication
  - The web UI is type-checked as it is built
- Documentation
  - [Getting-Started.md](Documentation/Getting-Started.md): only how to install WTF, and what you will see. The rest is
    in [Reference.md](Documentation/Reference.md), now with https, and what the Windows installer does by itself

----

### 1.0d21 {2026-11-28}

#### TLDR
- **Upgrading from 1.0d20 starts a new, empty database** (`db-localDBDir-v2`): 1.0d20's filled up with empty duplicate
  devices - thousands of them, on a busy network. The names, tags and notes you gave devices and networks stay in the
  old one (`db-localDBDir-v1`, left on disk, unused). A database named by hand in AppSettings.json is kept.
- Use Stroika 3.0d25
- New: a Docker image for Linux (`sophistsolutionsinc/whythefuckismynetworksoslow`), a .deb for Ubuntu 26.04, and a
  Getting started guide
- Stability: two crashes fixed - an occasional one (about weekly), from races in Stroika 3.0d25's caches, and one at
  every start once the database held a device naming a network interface it had no record of
- Far fewer duplicate devices and networks; a rename (or tag, or note) no longer gets lost; the Devices page copes with
  thousands of devices
- Discovery: a device that says goodbye (ssdp:byebye) leaves the list, device icons are fetched again, WTF stops
  promptly
- Windows: uninstalling removes WTF's firewall rule; WTF no longer quietly takes over a port another program is using
- Known: a phone or laptop with a private (randomized) Wi-Fi address, and each docker container start, still shows up
  as a new device - the rollup rework (Documentation/Design.md) is next
- Known: on Windows, only that computer can open WTF's page until you allow its port in Windows Firewall
  (Getting-Started.md says how) - neither WTF nor its installer opens it, in 1.0d20 either
- Known: on Windows, Event Viewer starts each of WTF's messages with "The description for Event ID '100' ... cannot be
  found" - the message follows it (https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/105)

#### Change-Details

- Backend
  - Database
    - A new default database, `db-localDBDir-v2`; an AppSettings.json naming 1.0d20's default (`db-localDBDir-v1`)
      moves to it, with a warning
    - Backup: a thread abort inside it is passed on, not logged as "Failed to backup database" and swallowed (latent)
  - Rollups (IntegratedModel)
    - The first rollups at startup run in parallel, and each stored its own new ID for a newly seen MAC - 1.0d20's empty
      duplicate devices; networks did the same
    - A rename, or any user setting of a device or network, was often lost - undone by a rollup refill running at the
      same time
    - Faster refills: a device already in a rollup is not judged again by its addresses, and a new MAC or a new network
      no longer recomputes every rollup
    - `/api/v1/networks?ids=[<raw network id>]` crashed the service
    - A device naming a network interface the database had no record of crashed WTF at every start - now skipped, with
      a warning; and the database no longer stores devices or networks naming such an interface
    - A network appearing while WTF ran left the devices on it attached to network 00000000-... (undefined behavior;
      Debug builds asserted)
    - A change to a device's user settings could fill the network-interface rollup, which it never used, while holding
      the device rollup's lock
    - An unexpected exception caching a device's icon stopped the request; a stop during the startup purge of network
      settings was swallowed
  - Discovery
    - SSDP held Stroika's SSDP thread for seconds per packet, and dropped every ssdp:byebye
      (https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/93); a device that never answered its
      description request held it for minutes (now 5 s); a failing description was fetched again for every device
      advertised there; description URLs ignored URLBase
    - The port scanners, ssdp:byebye and rescans blocked every reader of the device list during their reverse DNS
      lookups
    - Merging into the device list could retry without limit, sleeping longer each time
    - This machine's device lacked its host name when another discoverer found it first
    - A gateway missing from the cached ARP neighbors left its network without a gateway MAC - so it looked like a new
      network
    - An interface's own IPv6 /128 stayed among its network's address ranges
    - Stopping WTF could wait for a whole pass over the ARP neighbors; the networks timer leaked
  - Device icons (BLOBMgr): a stored URL's icon was never fetched again
    (https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/96); duplicate records broke its lookup;
    adding one was not atomic
  - Web server
    - On Windows, WTF silently took over its port from another program listening there - now it fails, logging the
      conflict, as on Linux
    - index.html is no-cache, so a reload after an upgrade gets the new UI at once; a missing file is a 404, not
      index.html
    - A malformed `ids=` argument, or a malformed PATCH body, got 500 (server error), not 400 (bad request)
    - The About page's median of running API tasks mixed in the active-connection count; the API help named
      FullRescan's argument device (it is deviceID), and doubled Scan's path
  - Model: the API's JSON and the stored documents are unchanged. NetworkInterface's mapper listed fBindings twice (a
    WeakAssert at every Debug start)
  - Stroika 3.0d23 -> 3.0d25; deprecated names replaced. Two races in 3.0d25's SynchronizedTimedCache could crash WTF -
    the likely cause of its occasional crash (https://github.com/SophistSolutions/Stroika/issues/1305,
    https://github.com/SophistSolutions/Stroika/issues/1306) - worked around until 3.0d26
    (Common/SynchronizedTimedCache.h)
- HTMLUI
  - With thousands of devices, most device fetches failed (ERR_INSUFFICIENT_RESOURCES), and the Devices page loaded
    about 10 devices a second, slowing as it went
- Installers
  - Windows: uninstalling removes WTF's SSDP firewall rule
    (https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/13)
  - .deb: on Ubuntu 26.04 installing never stopped, started or restarted the service; a .deb built as a user (not root)
    installed its files owned by that user
  - Docker: an image for Linux, made from the Release .deb (Installers/Docker); CI publishes it - `:dev` from v1-Dev,
    `:<version>` and `:latest` from v1-Release
- Build, CI
  - Windows: Visual Studio 2026 only - the default configurations, CI's build image, and the solution (VS2019's deleted)
  - Linux: each Ubuntu's default g++ (and ARM cross g++), not a list of versions; CI builds Ubuntu 22.04, 24.04 and
    26.04
  - DockerBuildContainers: Ubuntu 26.04 and Windows VS2026 images; targets to build on the host network, test-install a
    .deb, and run a test container. They are built on the images of WTF's Stroika release (3.0d25), not Stroika's
    `:v3` - Windows CI failed once `:v3` moved past WTF's Stroika
  - make clean no longer deletes the built products; Visual Studio and VS Code IntelliSense fixes
- Documentation
  - Getting-Started.md: installing (.msi, .deb, Docker) - on Windows, allowing the port in Windows Firewall - the first
    minutes, settings and the port, logs, upgrading, uninstalling
  - Design.md (draft): where the data model is headed, and the migration to it
  - AGENTS.md, for agents (and people) working on WTF; README: the UI and the API share one port, 80 by default

----

### 1.0d20 {2026-05-01}

#### TLDR
- Use Stroika 3.0d23
- Major cleanups to database backend (Stroika DocumentDB support), rollups, refactoring, stability
- UI
  - major cleanups and depth, and user settings, editable, notes etc. Still no IMPORTANT new functionality
    but fast and stable

#### Change-Details

- Backend
  - Configuration
    - Logging configuration
  - Refactoring 
    - Major restructuring of IntegrationModel code, separating concerns into dedicated files for DBAccess, RolledUpNetworks, RolledUpDevices, and RolledUpNetworkInterfaces.
  - Rollup Logic
    - **mostly new**
    - IntegratedModel::Mgr (where we do rollups)
      - Combines database values, discovered values, and synthesizes rolled up version
    - Network
      - Extensive refactoring of network rollup functionality, including fingerprinting algorithms, user settings integration,
        and efficient re-rollup handling. Introduced GenerateFingerprintFromProperties() method and cleaned up rollup logic.
    - Network Interface
      - Implementation of network interface aggregation similar to devices/networks. 
      - Added UI components for displaying network interface details, including attached devices and seen information.
    - use new GenerateFingerprintFromProperties () for Networks rollup logic (kept much of old logic ifdefed for future refernece - may want to move soem of that over)
    - Big rewrite of Network rollup logic (now much more efficent and should proplerly handle re-rollups as needed if rules for rollups change (rule change NYI)); much cleaner RolledUpNetworks object
    - on change network usersettings, invalidate rollups for networks
    - Same refactor for RolledUpDevices and RolledUpNetworkInterfaces
    - Caching rollup
    - Backend/Sources/IntegratedModel/Mgr: lots of code cleanups/refactoring; sb nothing functional changed
  - https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/38 - Common::PrioritizedNames support 
  - Database
    - Migration to new DocumentDB API
    - support for multiple storage backends (SQLite, JSON files)
    - database configuration features
  - improved startup/logging.
  - Execution/Exceptions
    - more DeclareActivity cleanups so better logging messages
  - Stroika
    - Upgrade from Stroika v2.1 to v3.0d23
    - Tons of changes to accomodate/take advantage
      - update DbgTrace format code to new style {} instead of %
      - ObjectVariantMapper
      - deprecated functions
      - compiler compatibility fixes
  - Misc Coding
    - capture this for c++20 language conformance
- Build Infrastructure & Docker 
  - Expanded Docker support for Ubuntu 22.04/24.04 and Windows builds
  - GitHub Actions workflows for continuous integration on Windows, Linux, and macOS platforms.
- HTMLUI
  - Show new Model features (like network address, name)
  - tons of cleanups 
  - Support showing snapshots and rolled up logic, and links between them
  - NetworkInterface 
    - code showing Seen range and showing it in breadcrumbs
    - format baud rate
  - Added network/device name editing with popup text fields
  - added tags support for devices
  - breadcrumb navigation improvements
  - context menus
  - filtering options (old networks, inactive interfaces).
  - Replaced MomentJS with Luxon for date/time handling
  - enhanced About page with API call tracking
- Model
  - ToString() support throughout
  - gateways and dns fields of networks now sets;
  - added fAggregatesFingerprints to network model object; 
  - Added 'priorited' names list to Network objects (as I had before to Devices)
  - devices user settings comparable
  - support for aggregation of devices/networks in usersettings
  - Seen
    - re-engineer date range mapper code for Seen - so uses kDateRangeMapper_ instead of global range mapper (lower-camel-case names happier in javascript)
    - capture network seen time in discovery instead of saying 'now' at top level of IntegrationMgr
  - renamed Device/NetworkInterface/Network::fGUID to fID
  - Prioritized names support
    - Networks, Devices
  - Network
    - gateways and dns fields of networks now sets; 
    - new fGatewayHardwareAddresses field of network
  - NetworkInterface
  - UserSettings
    - Tags: https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/39
      - network / devices rollups cleanups so usersettings drive combining of networks and devices. 
      - includes logic in backend and API to rollup
    - For NetworkInterface/Network/Device
    - support PATCH for /userOverrides/aggregateHardwareAddresses on /networks API (setting, but not code to handle rollups yet)
    - Device draft support for Device::UserSettings::fAggregateDeviceHardwareAddresses
    - Comparable support
    - Devuce
      - Device::UserSettings::fAggregateDeviceHardwareAddresses

----

### 1.0d19 {2022-09-10}

#### TLDR
- Use Stroika 2.1.4
- Better handle SQLLite BUSY exceptions (https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/35)
- Dont discover devices with no hardware address
- Re-use (where possible) rollup ids across runs (https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/69)
- html
  - Use luxon to fix dates sorting issue etc
  - Primitive throttling of requests
  - Added network external address

#### Change-Details

- Backend
  - Common/database
    - https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/35 - SQLLite BUSY exceptions timeout changes and comments to ammeliorate
    - db v13
    - https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/35 - reset  
      ~~~
      options.fBusyTimeout = 2.5s;
      options.fJournalMode = JournalModeType::eWAL2;
      ~~~
      and document much better choices with respect to this issue
  - WebService
    - fixed default port# used when no configuration
  - discovery
    - dont return devices with no hardware address
  - IntegrationMgr
    - refactor internals of DBAccess_ startup logic (newMgr code ) internal to IntegratedModel/Mgr.cpp
    - refactored device rollup code slighlty, to avoid race/quirk (not traditional race) on startup - due to fact that we pick which guy to roll into randomly and there is an ambiguity if there are partial overlaps.
    - https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/69: advisory cache hw addr to guid list when generating new guids for rollup devices and networks
    - better logging on bad rollup id merges; better logging/error recovery when bad load of devices from database
    - imporved startup logging about database load/read
    - Assure only one DB load for madeItToEndOfLoadDBCode (DBAccess code); 
  - Stroika v2.1.4
- html
  - small cleanups to networks details view (mostly added exteranl address)
  - use luxon in place of momentjs in a few places; and now API module/calls fills in dates as JS Date objects now (instead of strings); https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/42
  - primitive throttling of requests so if too many requests outstanding, we just drop our fetchactive on the floor
  - fixed lastSeenAt field in devices page so now sortable properly
- Documentation
  - README notes
  
----

###  1.0d18 {2022-08-12}

#### TLDR
- Use Stroika 2.1.3 (and react to many changes/new apis)
- html about page shows connection/database statistics
- BLOBS persisted
- Various fixes to rollups and discovery
- Default sort order better
- Aggregated objects now organized/labeled better by date in UI
- Docker container build improvements
- Better stability/reliability

#### Change-Details

- Todo Cleanup (moved 1/2 to using github issues)
- Backend
  - DB
    - refactor - migrated DB code to its own module, so I can use for BLOBMgr
    - update db name (version# so lose data from previous release)
    - Lots of fiddling with SQLITE BUSY EXCEPTION  - logging etc.
    - KEY FIX WAS using WAL, but also set:
      ~~~
        options.fBusyTimeout = 1ms;
        options.fJournalMode = JournalModeType::eWAL;
      ~~~
  - BLOBMgr
    - read/write from database
    - tweak error catch/report in TransformURL2LocalStorage_, and fixed regression in TranslateURL2BLOBSTORAGE code - when Updated location of API - needed to update URL we redirect to!
    - BLOB storage API (and database) makes contentType optional cuz missing from some URLs we try to cache
  - Discovery
    - network neighbor device discovery - throw away items with no network information (log still)
    - updated default generation of network name to default to geoloc city, not adapter name
    - improved SDSP/map to device types discovery code
    - do not return MyDevice in discovery code if it has no hardware address/attached network. Probably no point in 'discovering'it in that case, and it causes problems with rollup
    - support for retrying on SSDP startup failure (maybe done but need logging)
    - Added kKerberos_ = 88 to portscan (experiment)
  - IntegratedModel
    - code cleanups and bug fixes on device rollup of attached networks (often had wrong ids)
    - clarifed docs on Device Merge/Rollup and semantics on precedence. This hopefully fixes bugs with rollup not getting latest data; better merging of debug props; and static Synchronized<RolledUpDevices> sRolledUpDevices_; so hopefully no more bugs with rollup getting dups
  - WSAPI
    - sort by ePriority improved slightly so interesting items show more at the top
    - store Capturer inside WSImpl object so started automatically when app starts, and shutdown automatically before end of main
    - Added optional ids= parameter to GetDevices and GetNetworks WSAPIs
  - Misc
    - Use Stroika 2.1.3
    - use new Execution::IntervalTimer::Manager::Activator
    - use new Stroika Logger::Activator, and revisions to Logger API (more brevity and cleaner startup/shutdown)
- html
  - Lose html-react, html-vue2-vuetify2, html-vue3-vuetify3: if we need to revert to any of these technologiues, can find it in git history
  - several improvements to home page: smarter check for what netowrks to list in home page, check active, show last time seen, link on devices sub-link to restruction in devices page to that network
  - Home Page
    - minor cleanups
  - Devices
    - cleanups to device details page, truncateWithElipsis, and sort networks in device details page
    - minor cleanups to html code (better display in historical snapshots - and show fewer guids by default and hide buttosn that make no sense here)
  - Misc
    - Implemted html SortNetworks - so come in a better UI order (most recent top)
    - new GetAttachedNetworksAsNetworks() utility - used to sort networks
    - lose apparently unused icons in public/icnosna and updated favicon
    - npm update/upgrade to latest
    - minor html cleanups (FormatLocation)
    - fixed https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/36 -  sort aggregated by date and show in text of label eversince (fistr draft for devcies)
  - UI portability
    - fixed display of buttons on tablet (html) - use q-btn for Link2DetailsPage.vue
- Backend & HTML
  - use new boot/configuraiton mechanims so on app startup, we automatically fetch a json config file from the build directory (can be filled in my C++ app without recompilign); and integrate  this with the rest of the startup app configuration stuff- refactored
  - adjusted WSAPI path to include /api/v1/ at start of API code
  - fold togetehr GUI and WS connection managers into one pool. CAN be separate, but really no need and probably simpler - at least to configure - if not separate (no more port 8080, just all on port 80)
  - use database ORM operation hooks; then used that for new OperationalStatisticsMgr which provides stats for recent API call times and DB access times
    and provided UI display of these in about page
    - use new Stroika IntervalTimer code to peridocally check number of active WS tasks and added that to reprorted statistics (I think completiing new stats in about info project, except for UI)
  - New 'seen' support - replaced lastSeen (in backend, datamodel, database, and GUI) with structured 
    seen range and 'ever' alias for having these combined.
  - OS Category
    - Added majorOSCategory field to WSAPI OperatingSystem object; and used that instead of search through fullVersionedName for keywords in ComputeServiceTypeIconURL () - so more localized in C++ code (actuall stroika or OS data) categorization and just used in GUI: should allow omre cases of raspbian and ubuntu to now show with icons (testing)
- Build System etc
  - github actions switch to macos-latest
  - Fixed docker container build
    - Added optiopnal build  INCLUDE_OPENSSL and INCLUDE_HANDY_DEV_TOOLS in docker files (defaults off)

---

### 1.0d17 {2022-06-30}

#### TLDR
- Minor backend fixes
- Nearly full rewrite of UI, based on Vue3/Quasar instead of Vue2/vuetify; UI slightly changed, but mostly the same look and feel

#### Change-Details
- Backend
  - Stroika 2.1.1x (almost point release)
    - fix windows hardware addresses to use : instead of -
    - workaround issue with Logger::Shutdown () - taking a long time
    - fix for serializing / deserializing CIDRs; 
    - latest stroika (maybe fix shutdown)
  - new IntegrationMgr function GetCorrespondingDynamicDeviceID (), and used that in the RefreshDevice WSAPI to allow rescan of aggregated devices; and cosmetic cleanups
  - uppded DB filename version to db8 cuz of incompatible change in database format (still no upgrade logic in place)
  - renamed DevicesMgr::sThe.InitiateReScan -> DevicesMgr::sThe.ReScan (); fixed  bug in GetCorrespondingDynamicDeviceID () - was looking at wrong list for dynamic device ids;
- html / UI
  - Experimented upgrading to vuetify3, but its not close to ready
  - Experimented with using react instead of vue
  - Switched to using Quasar, and vu3 3
    - this was a huge change - almost a total rewrite of html
    - major cleanup of internals of typescript and html code
  - html makefile fixes - copy html file and use cp not ln -s

---

### 1.0d16 {2022-05-22}

#### TLDR

- Backend now built using [Stroika 2.1](https://github.com/SophistSolutions/Stroika/v2.1) released version
- Fixed important Rollup (aggregate devices/networks) bugs
- fixes to rollup code and (super rare) deadlock issue
- some improved debug logging for other minor discovery issues
- build with github actions fixed

#### Change-Details

- same as 1.0d15 (typo)

- Backend
  - Use Stroika 2.1 (final released version)
    - [Release Notes](https://github.com/SophistSolutions/Stroika/blob/v2.1/Release-Notes.md)
    - react to stroika update(s): no more run2idle server stuff - just arg to run-directly
  - added misisng SuppressInterruptionInContext in Activator DTOR
  - Rollup (aggregation) of devices fixes:
    - various cleanups to Rollup code: mostly fixed issue with fLastSeenAt not rolled up correcly (randomly showed old date). Still could use work, but better
    - fixed significant bug with rollup - networks and devices - and perhaps tweaked perforamnce. Sometimes on raspberrypi I was seeing the self-discvered self-device was repeasted thousands of times. Cuz had no network attached (separate bug looking into)  : but rollup in that case didn't roll it up so it got repeated. If two raw devices have same ID, then consider them rolled up, and not a new rolled up device
  - extra debug logging/notes in json output
    - added debugprops for MyDeviceDiscoverer_-At, and further updates to device fDebugProps to make easier debugging of where data comes from
    - unclear why sometimes rasperrypi device discovered with Created-By-MyDeviceDiscoverer but no networks/interfaces' So add extra fDebugProps debug loggint to see more
    - added debug prop to debug why smoemtiems I find devices on linux with no attached networks
    - Added debugging stuff ot see why we get 'Unkown' device added on linux/hercules
  -  Hopefully temporary workaround for https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/23 - deadlock bug
  - edit .service file so on failure, it auto-restarts (crashed on raspberrypi)
  - negative caching of reverse DNS lookup failure

- Build System
  - use DETECTED_HOST_OS from latest Stroika in makefiles'
  - update Microsoft.Cpp.stroika.AllConfigs.props and ExecutablePath for latest stroika (so should work with MSYS)
  - vs2k22 project and sln files
  - added symbolic links to Workspaces/VisualStudio.net/Microsoft.Cpp.stroika.ConfigurationBased.props etc and props loads in vsproj file so can build properly from visual studio
  - update .vscode files from recent Stroika Skel work
  - ubuntu 22.04 support
    - docker containers
    - github actions
  - github actions:
    - was broken, now fixed
    - fix download directory for uploading artifacts
    - check IncludeDebugSymbolsInExecutables before stripping for build of installers
    - workaround https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/22 by disabling asan on raspberrypi builds
    - includeInDevBranchBuilds true for ubuntu-20.04-X2-raspberrypi

- html
  - update dependent components
    - upgrade core-js
    - latest typescript
    - npm update/audit fix
  - tweaked html for about page

---

### 1.0d14 {2021-12-26}

#### TLDR

- Improved Stroika/Internals: performance and webserver especially
- Peristence of measurements
- IntegratedModel layer that rolls up different snapshot/historical devices into integrated current model; can view aggregaged instances in UI, or rollup
- Better about/stats page, showing memory and CPU etc usage

#### Change-Details


- revised WSAPI for About - returning list of components - About API and current process and currrent machine info, combined IO rate data etc

- IntegratedModel
  - IntegratedModel::Mgr  () model now written to DB, and loaded on each startup, so we have history - for devices seen on a network (not working perfectly, but somewhat) - writing networks/devices to DB (works using ORM)
  - Added aggregates to device and network model: new WSModel aggregatesIrreversibly idIsPersistent  and historicalSnapshot fields for network, and device objects
  - draft (dynamic) rollup logic for devices and networks: WSAPI for getall just returns rollups, but GetByID returns rollups or individuals and each rollup has a list of 'aggregates' (not yet shown in UI) whcih compprise that rolled up object


- Stroika 2.1b15
  - [Release Notes](https://github.com/SophistSolutions/Stroika/blob/v2.1b15/Release-Notes.md)
  - react to changes, like configuration name changes for windows, KeyedCollection, CallerStalenessCache <void,RollupData> to lookup rollups, default/move CTORS, ...
  - Updated Webserver implementation to reflect Stroika changes/features, like Cache-Control, etag support

- Builds
  - lose support for CircleCI (since too painful to debug problems due to limitations on number of builds per week)
  - improved support for running docker containers (esp for local sophists dev - dev-containers

- Discovery
  - Fixed SSDP discovery code to not discover devices with no network (due to kIncludeLinkLocalAddressesInDiscovery suppression)
  - lastSeenAt support for Network objects in Merged datamodel, and in UI

- HTML
  - better network name display support
  - Small cleanups to HTML GUI for devices and netowrks (dont include id in name line) and todo docs
  - npm audit fixes, including sass instaed of node-sass (since later appears deprecated)
  - 'last few minutes' filter in html ui
  - try checking in package-lock.json for html code
  - display lists of aggregates (primitive)
  - On NetworkDetails component - added extra field for networkInterface objects and displayed here (flickery but OK for now); redid Vuex code to not use mutations.mts file (simpler without and I dont see teh value of teh indirection)
  - DeviceDetails compoent no longer takes networks as arguments (autocomputes but not yet correctly); vuex store fixed to handleupdate of device or devices list and network or networks list, with separate fetches etc, and  fixed so does reactivity properly with Vue.Set() - needed for vue2; property argument is now deviceID not device, and all the data computed inside, with dyncamic fetche sand fetches right networks used, not all curreent networks
  - fixed network/networkdetails html code like I just did for devices - so polling etc done in subcompoennt and all we pass in is id argument; and at same time supported getting non-rollup networks displayed

- OpenAPI
  - very early rough draft of OpenAPI spec for API

---

### 1.0d13 {2021-01-17}

#### TLDR

- Fixed bug causing scan to over-report devices, and added GUI/API to allow rescan of a device.
- Improved performance

#### Change-Details

- New IntegratedModel::Mgr class - placeholder for future expansion (persistence)
- Makefile 'clean' fix
- Rescan-Device WSAPI, and GUI
- Fine tuned WebServer configuration so runs more threads and better performance

- Stroika 2.1b9
  - [Release Notes](https://github.com/SophistSolutions/Stroika/blob/v2.1b9/Release-Notes.md)
  - Improves network device enumeration to report network addresses and ranges properly.

---

### 1.0d12 {2021-01-07}

#### TLDR

- Major GUI cleanups - so now browsing a network and set of devices works well.
  Still no performance monitoring in GUI, nor anything editable or persistent.

- Small backend and build system improvements

#### Details

- html/gui
  - Major cleanups
    - Devices page and Networks page listbox now work well, with both list views doing the same expando style view details
    - Use components much more, and put details view for devices and networks into a component
      - now devices and networks list pages have details that can be popped into separate monitoring window
    - Menus and breadcrumbs now work cleanly (and display properly)
    - Draft HOME page
    - Cleanup all the noisy warnings/issues with the vue code - both static es-lint warnings as well as dynamic warnings in the chrome debugger.
    - new Filterbar, defined separately in each page, and done decently for Devices and Networks pages (merged search there, but now also other filters); this required lots of work on the app-bar functionalty and moved it from App.vue to component used in each page view. It shows filter summary including number of matches.
  - Minor cleanups
    - html: lose a Watch() call that got warnings and didnt appear to be needed
    - cleaned up router usage
      - eg. support selectedNetwork query argument to devices page (see <https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/14>)
    - use vue-json-viewer to display debugging json code
    - cleaned up confusion between networks and attachedinterfaces to devices output: for now attachedinterfaces only MINIMALLY (for debugging) supported. Will want to support a bit more later.
    - Added services panel in devices pages
- Build System
  - Improvements to github action workflows
  - npm latest components (but cannot switch to vue 3 yet cuz no migration tool yet)
  - Cleaned up most build eslint warnings
  - configuring branch to build in github actions so you can force a rebuild using the release workflow using the DEV branch
  - vetur.config.js file so it finds the package.config file and editing in vscode works better
- API-Server
  - map OracleVM MACADDR to mean type is new Virtual-Machine; and html: support that Virtual-Machine type and other gui cleanups
  - Added a few extra ports to scan
  - Improvements to device scanning logic (fixed bug with 0 GUID); and improvements to guessing types (and new device/service types)
  - tweaked (json not string a few) fDebugProps (need stroika improvement to add the rest)
- Notes/Docs
  - DeviceDiscoveryHints.md file

---

### 1.0d9, 1.0d10 {2020-12-24}

- Fixed small issue building raspberry pi image

---

### 1.0d8 {2020-12-24}

#### TLDR

- Update to Stroika 2.1b8
- Start rewrite of UI for list of devices/networks pages
- Build support using docker, and build using github actions
- Backend discovery improvments, including port scan, ping etc

#### Details

- Build System
  - Docker
    - Created docker configuraitons to facilitate simple builds with docker windows, and unix
  - \<Import Project=Microsoft.Cpp.stroika.AllConfigs.props to fix intellisense
  - CI
    - Support build on circleci
    - support build with [Github Actions](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/actions)
    - travisci: added support for this but then deprecated/removed since TravisCI gave up support for opensource
  - new ReleaseScript.md showing how to build images for release using docker and copy back to current directory
- Update to Stroika 2.1b8 and various updates reacting to new features and APIS
- Backend code
  - fixed performance issues with discovery and webservices
  - use Socket::Connect(...timout) for discovery, and scan tests
  - Use Bloom Filter to track discovery (for large) networks
  - BLOBs Mgr: has Activator class (CTOR/DTOR) for static module init; moved fields into instance (from static); added AsyncAddBLOBFromURL/Lookup mechanism / data to track mapping of URL to GUID for BLOB
  - optional ScanParameters to ScanPorts() so can scan more quickly
  - lots of cleanups to Device code - adding fKnownOpenPorts prelim variable - and storing in debug props for debugging - shows found scanned port #s, and reorganized scanning code so does a better job with scan checks (still alot to improve here)
  - lastSeenAt support in web service API
  - KnownDevicePortScanner implementation
  - run ping check on background existing devices rnadomly trying each port
  - did draft of Device::GetPreferredDisplayInternetAddresses () and used to replace Unknown name with better default name (ip addr) - using new Stroika Iterbale::Join
  - map IPP/LPD services (with manufacturer has hewlet packard, epson etc) - as type Printer
  - replace use of Set with BloomFilter for randomly exploring network in RandomWalkThroughSubnetDiscoverer*::Checker*
  - treat ssdp device type urn:dial-multiscreen-org:device:dial:1 as media player
  - added debugProps for a few more things (name of device related) so can debug easier from web gui
  - Added ICMP ping check to list of open ports checked for known devies, and also updates last-seen-at field
- HTML Web GUI
  - added .prettierrc
  - new logger module mostly to address console warning
  - upgraded version of typesript and vue-router (npm upgrade)
  - Deprecated old Devices/Networks GUI, and added new experiemntal listbox based one
  - added breadcrumbs UI
  - refactored devices code in new device ui so instead of using slots, we prodcue a nrew devicesAsDisplayed object so it works with search. Then redid the serach code to use a global vueex searchString and set that from toolbar search
  - lastSeenAt and use vue.moment to display
  - show open ports in device details page
  - switched devices pages (html) to using embedded expando content instead of showing selected items in area below list
  - include operating system icons, Printer.ico, etc...
  - minor tweak to devices page, and on networks page, fixed compute of number of devices on that network

---

### 1.0d7 {2020-01-11}

- https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/compare/1.0d6...1.0d7
- Use Stroika [v2.1a4](https://github.com/SophistSolutions/Stroika/tree/v2.1a4) ([Stroika Release Notes](https://github.com/SophistSolutions/Stroika/blob/v2.1a4/Release-Notes.md))

  - many changes (e.g. improved CIDR, SSDP, locking, new SystemFirewall setup)

- CI systems

  - CircleCI - builds there automatically (Linux only so far), and produces installers which can be distributed (x64, and raspberrypi .deb files)
  - TravisCI

- Device discovery

  - experiment with different locking strategies (I think much improved)
  - improved ip address filtering
  - CIDR fixes
  - SSDP improvements (much from stroika)

- Network discovery

  - genCIDRsFromBindings() now supports removing subsumed networks (cuz I saw that in Barharbor hotel)

- Device Introspection

  - first rough draft of port scanner

- UI

  - basic sorting support
  - visual transitions as lists change

- Build System

  - For windows, react to Stroika configuration changes, and use makefile based projects
  - cleaned up makefile for html - so builds out of IntermediateFiles (so can build multiple configs without interference)
  - added windows configuration Release-Logging-U-64

- new BLOBMgr - and WSAPI for getting BLOBs, and storing them (for icons)

---

### 1.0d6 {2019-06-19}

- https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/compare/1.0d5...1.0d6
- Use Stroika v2.1d26 [(Stroika Release Notes)](https://github.com/SophistSolutions/Stroika/blob/v2.1d26/Release-Notes.md)

  - many adaptations for this, including
    - use new URI class instead of URL
    - new WebServer Router support for regex matching
    - Switch to using IO::Network::Neighbors to fetch neighbor info
    - GetSystemConfiguration\* changes
    - cleanups to constexpr DefaultNames usage
  - Contains critical fix to CIDR parsing that was causing bad internet address matching

- Build System

  - added make release-directory target
  - Switch to VisualStudio.Net-2019

- Discovery

  - Discovery generally works much better (gathering more stats and small fixes to accuracy)
  - Discory::NetworksMgr now handles IPv6 addresses too, except it intentioanlly omits link-local addresses from the 'networks'
  - new kIncludeMulticastAddressesInDiscovery{false},kIncludeLinkLocalAddressesInDiscovery{false};
    flags to help testing (we want off I think but sometimes helpful to turn on to see extra data)
  - SSDP discover Icon and store in model/WSAPI
  - support new EthernetMACAddressOUIPrefixes module - include this into manufacturing info (if not gotten from SSDP)
  - use Caching layer for DNS lookups (besides DNS cache)
  - SSDP Client searcher now re-searches periodically
  - new kInclude*SSDP_Discoverer*, kInclude*MyDevice_Discoverer*, kInclude*Neighbor_Discoverer* flags to help testing

- WSAPI

  - Support sorting (and speced out but not implemented) filtering of device lists (by Type, Priority, Address, Name)

    ```bash
    curl 'http://localhost:8080/devices?recurse=true&sort={"searchTerms":[{"by":"Address"},{"by":"Priority"}],"compareNetwork":"192.168.244.0/24"}'
    ```

  - Large refactoring:
    - new NetworkAttachmentInfo subobject
      containing list of ipaddresses and hardware addresses
      grouped by network (not network interface - was by device)
    - this replaces ipaddresses list in device
    - fixed logic for adding router type to check matching addr between gateways and given device
  - debugProps fields in WSAPI

- HTML GUI
  - Fixed link for open external device (presentation url)
  - tweaked tslint.json and ran npm run fix to apply them
  - Fixes navbar so it is fixed to top when scrolling
  - Fixes about page rendering error
  - Adds basic support for polling networks and devices for changes every 10 sec
  - use new sorting code to provide a better default sort of devices
  - dont set details of URL path in env file, but compute it from other variables (soon in the store).
  - updated GUI for new WSAPI structure (list of ip addresses) and also show hardware address
    and a few other things that were lists, include all of them.
  - display new WSModel structures for device, such as Manufacturer, Icon

---

### 1.0d5 {2019-03-08}

- https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/compare/1.0d4...1.0d5
- Use Stroika v2.1d20 [(Stroika Release Notes)](https://github.com/SophistSolutions/Stroika/blob/v2.1d20/Release-Notes.md)
- Improved error handling/reporting
- refactor network and device discovery (big change - incomplete)
  - restructured so more modular: each module pursues discovery in dependently and accumulates in common store
  - internal caching in discovery and lookup code
  - improved naming/detection of network and device information/details (names, types, etc); more SSDP info displayed
  - fixed bug where duplicate devices appeared
  - did very rough draft implementation of arp-based device discovery
  - rough draft reverse DNS device name lookup
- lose bogus home page, and improved about page, and presentation url displayed for devices

---
