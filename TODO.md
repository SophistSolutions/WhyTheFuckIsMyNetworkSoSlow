# TODO

**Note:** This file is for **short-term** TODOs only - a scratch list to hand context between work sessions and machines,
and to brief agents (human or AI) picking up a task. It is not a roadmap, issue tracker, or design doc: long-range ideas
are in `TODO.txt` and https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues. Prune entries as they are
done.

## Open

- **Home page, next** (2026-12-10; it shows each network's verdict, hops, this machine's traffic and the watched devices):
  - The connection as the router counts it - its capacity, and the traffic of every machine behind it - from the router
    over UPnP IGD, where it offers that (Design.md's Measurements, "Not yet").
  - "What changed": a device new or gone, a slow spell, a new public address - from an event timeline (also "Not yet").
  - Judge each hop against its own usual, from its past days, not the fixed limits in `html/src/utils/Health.ts`.

- **Settings: which are kept where** (LGP 2026-12-08: an organizational question, to answer at some point). Three
  places now: AppSettings.json (what WTF needs before its database opens, or must agree with things outside it - the
  port), the database's settings document (what to measure), and the browser's localStorage (how each page was last
  viewed: `useViewOptions`). And once WTF instances share data (Design.md, Peers), which of each are shared between them.

- **Device rollup: survey and analyze it before fixing** (LGP 2026-10-22: "That logic is crap" - medusa's UI lists over
  1000 devices, and counting). medusa's `/api/v1/devices` on 2026-10-22 (1.0d21x, on its kept database): 6180 devices -
  - **First (LGP 2026-10-23): the 5734 empty records.** Each is 173 bytes of JSON - an ID and a user setting holding
    one MAC (`userOverrides.aggregateDeviceHardwareAddresses`); no network, no ports, never seen. Between them they hold
    only 24 distinct MACs (21 randomized): 26:a2:62:0b:df:df and e2:dc:30:1b:25:23 have 1468 records each,
    92:e7:c9:41:39:66 1460, four more 305-372; 17 of the 24 are also on a real device (counted 2026-10-23 - still 6180
    devices). The cause, fixed 2026-10-29 (`FindOrCreateDeviceID`): the first rollups at startup run in parallel (#23's
    workaround), and each stored its own new ID for a MAC new to it - 6 records for one MAC in one protagoras run. The
    records already stored get no cleanup code (LGP 2026-10-29): a new default database, `db-localDBDir-v2`, also for an
    AppSettings naming 1.0d20's `-v1` (2026-11-05); a database named by hand (protagoras' `db-v19.db`, medusa's
    `db-v20`) is kept. Networks had the same bug (`FindOrCreateNetworkID`, 2026-10-29). Since 2026-12-02 none is
    listed: those records are anchors, in their own tables, and a rollup is listed once something rolls into it (#90).
  - 176 docker containers (docker0 133, the second bridge 43): a new random MAC per container start, so a new device.
  - 274 on the LAN: 83 with a global MAC (83 distinct - fine); 191 with only randomized ("locally administered") MACs -
    phones, laptops, watches with private Wi-Fi addresses: "Mac.lan" is 8 devices, "iPhone.lan" 5, "Watch.lan" 4.
  - The cause: `ShouldRollup_` (RolledUpDevices.cpp:282-312) identifies a device by its MAC alone (by IP when it has
    none).
  - Ideas, biggest payoff first: (1) list no device that has no data, expire the automatic records (those holding only
    the MAC) not seen for N days - 6180 -> about 450; (2) for a randomized MAC, match
    on what is stable - host name with type, OS and open ports, the SSDP UDN, a new MAC on the IP a same-named device
    just left - and let the user merge and split (#59); (3) fold devices on a host-internal network (docker0) into the
    host, once Stroika #1248 says which networks those are (as #94); (4) by default, show the devices seen recently
    (#57, #61). Related: #58 (design doc for IDs), #67, #53.
  - **The plan: Documentation/Design.md** (reviewed by LGP 2026-12-01), its Migration section. Step 1 is built on
    Stroika 3.0d25, its interface types as they are; 3.0d26's are mapped into the network rule at that upgrade.

- **TSan testing** (LGP 2026-11-28: part of the development plan): a ThreadSanitizer build of WTF, run under load - before
  each release, and after each Stroika upgrade. A scratch run on medusa (2026-11-27, 1 hour, no crash) reported 6 data
  races (one Stroika race, already fixed on v3-Dev) and WTF's own `DBAccess::Mgr` lock order. To make it routine, from
  that scratch setup (medusa:/Sandbox/claude/wtf-load):
  - A `Debug-TSan` configuration, Linux g++ only, and not a default one (`make all` would build it everywhere) - in
    StroikaRoot: `./configure Debug-TSan --config-tag Unix --compiler-driver g++ --apply-default-debug-flags
    --sanitize none,thread --block-allocation disable --mongo-cxx-driver no --trace2file enable`
  - The load scripts, into the repo. Four phases of 15 minutes, each adding load: 8 API readers (the UI's requests,
    by-ID fetches, blobs, bad requests); then 2 clients that drop connections mid-request, 2 user-settings patchers,
    and docker networks and containers coming and going; then 48 fake SSDP devices; then bursts of 24 more readers. A
    watcher stops the run at a crash. WTF runs in a container on the host network, on its own port, with a copy of a
    database.
  - `TSAN_OPTIONS=suppressions=<StroikaRoot>/Tests/ThreadSanitizerSuppressions.supp:halt_on_error=0:second_deadlock_stack=1:history_size=4:log_path=...`,
    and a script that groups the reports by source location.
  - A step in ReleaseScript.md, before "Push `v1-Dev`": each new report triaged - a Stroika race gets a Stroika issue,
    a WTF one gets fixed.

- **SSDP "last seen"**: once https://github.com/SophistSolutions/Stroika/issues/1256 gives `SSDP::Advertisement` the
  time it was heard, `SSDPDeviceDiscoverer_::Refresh_` extends seen.UDP to when each advertisement was last heard, not to
  now - today a device that leaves without a byebye looks seen until its max-age runs out (often 30 minutes).

- **Windows, SQLite database: a Debug run exiting after an error asserts** `winMutex_isInit==1` (sqlite3.c) and hangs in
  the assert dialog: `DB::sConn_` (Common/DB.h), a static, closes after Stroika's `sqlite3_shutdown`, itself run at
  static destruction - https://github.com/SophistSolutions/Stroika/issues/1276 (3.0d26). Once it is fixed, re-test with
  protagoras' `db-v19.db`; WTF should need no change.

- **Idea, low priority (LGP 2026-12-03): name docker containers.** A container on the docker host's bridges (docker0,
  br-*) is listed by its IP: nothing on the network names it. Docker knows the names: one `docker network inspect` per
  network gives each container's name, IP and MAC, matched to WTF's devices by MAC. Run the docker CLI through Stroika's
  ProcessRunner (no Stroika change); it needs `/var/run/docker.sock` (root or the docker group - and in WTF's own image,
  the socket mounted, which is root on the host: opt-in). Docker's API over that socket directly would need Stroika's
  HTTP client to speak over a unix socket. Fits with folding such devices into their host (Device rollup, idea 3).

- A Debug .deb build on 2026-10-22 logged "dpkg-deb: error: tar subprocess was killed by signal (Broken pipe)" in
  DEB-Installer-Build.Out, though make succeeded and the .deb was complete; not reproduced (three clean builds 10/23).

## Watching

Not work items: checks to run now and then, raised only when one finds something.
