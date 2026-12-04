# WTF design: snapshots, identity, aging, measurements, peers

**Status: DRAFT (2026-10-30; Migration added 2026-11-02; reviewed by LGP 2026-12-01)** - the direction, from design
discussions; not a description of the code. "Where the code stands" near the end says what exists today, and
"Migration" how to get from there to here.

## Goal

WTF finds the networks and devices it can see and keeps their history. The direction: collect enough measurements to
tell, when a network goes bad, what is wrong and where.

Mostly that means the host's real wired or Wi-Fi network. Virtual ones - VPNs, docker, Hyper-V, WSL - matter only
sometimes: getting them roughly right is enough.

## Principles

- **Record what was seen; derive everything else.** Rules - identity, aging - can then change without losing information.
- **Every object needs an identity** - networks, devices, network interfaces. Automate it as far as possible. It will
  sometimes be wrong, so users can override it.
- **WTF stops and restarts.** What it saw must survive that: that is what snapshots are for.
- **Old data is worth less than new, and is used differently.** Keep detail for recent data, summaries for old.

## Three layers

```
 1. SNAPSHOTS   what was seen, by which observer, when - no identity
        |
 2. ROLLUP      gives identity to the objects in the snapshots: which are the same thing, and its ID
        |       (automatic rules, overridden by the user's)
 3. VIEWS       what the UI and API show about each identified object: its merged properties and stats
                (computed, never stored)
```

## Example: a laptop, its router, one network

WTF runs on a laptop on home Wi-Fi. (Documentation addresses: 203.0.113.x, and MACs from 00:00:5e:00:53:xx.) Its
snapshot for one 5-minute bucket (bucket sizes are open - see Aging):

```
observer  instance I1 (the laptop), through its interface "Wi-Fi"
bucket    2026-10-31 10:00-10:05 UTC

network   range 192.168.0.0/24, gateway 192.168.0.1, gateway MAC 00:00:5e:00:53:01, external 203.0.113.7
          seen 10:00:12-10:04:42, 10 times

device    MAC 00:00:5e:00:53:22, IP 192.168.0.23, name "laptop", seen as: this host
          on network (192.168.0.0/24, gateway 192.168.0.1, gateway MAC 00:00:5e:00:53:01)
device    MAC 00:00:5e:00:53:01, IP 192.168.0.1, name "router.lan", seen by: ARP, SSDP
          on network (192.168.0.0/24, gateway 192.168.0.1, gateway MAC 00:00:5e:00:53:01)

measure   ping RTT, Wi-Fi -> 192.168.0.1 (00:00:5e:00:53:01): min 1.8 ms, avg 3.1 ms, max 9.4 ms, 60 sent, 0 lost
measure   Wi-Fi signal: avg -58 dBm, min -63 dBm
```

No IDs anywhere: a device says which network it was on by that network's attributes.

Rollup makes three objects from it:

| Object | ID | Anchored on |
|---|---|---|
| network "Home" | N1 | 192.168.0.0/24, gateway 192.168.0.1, gateway MAC 00:00:5e:00:53:01, external 203.0.113.7 |
| device "laptop" | D1 | MAC 00:00:5e:00:53:22 |
| device "router.lan" | D2 | MAC 00:00:5e:00:53:01 - also N1's gateway |

What happens next:
1. **10:07, the external-address lookup fails.** The network row has no external address - a different key, so its own
   row. Rollup: nothing known on both sides differs, and the gateway MAC matches, so it is N1.
2. **11:00, WTF restarts.** The same attributes give the same keys; the 11:00 bucket's rows are just the next rows.
   Nothing about the restart needs storing.
3. **A second instance, I2, on a wired desktop.** Its rows say observer I2, interface "Ethernet". The same network
   attributes make it N1; the laptop (MAC ...:22, seen by ARP) is D1, the router D2. When the laptop's ping to the
   router climbs and the desktop's stays flat, the fault is the laptop's Wi-Fi, not the router.
4. **Next week the ISP changes the address to 203.0.113.99.** A known difference, so a new network, N2 - rollup errs
   toward splitting. If it is the same network, the user merges N2 into N1.
5. **Two weeks on, aging** turns these 5-minute rows into hourly ones - row by row, never combining two keys, so every
   rule can still be re-run over them.

## Snapshots

- A snapshot records the attributes of something as seen, the observer (which WTF instance, through which of its
  interfaces), and when. For example:
  - a device: MAC, IP, the network it was on, host name, how it was seen (ARP, SSDP, ping, ...);
  - a network: address ranges, gateway IPs, gateway MACs, external address.
  
  Attributes not known at the time are left empty.
- **A snapshot carries no identity.** Whether two sightings are the same thing is rollup's decision, not the
  collector's. Rollup can merge later; nothing can split a merge already stored. And snapshots from several observers
  then combine without conflict (see Peers).
- **Stored by its attributes (its key), not by an ID.** A sighting with the same key in the same time bucket extends
  the same row - after a restart too. A changed attribute makes a new key; a stored row is never overwritten with
  different attributes.

## Rollup: identity

### Identity is the attributes, not a hash

WTF has always decided identity by comparing attributes, and their choice has changed over time. It did the comparison
through a hash - a fingerprint - and that was the flaw: a hash says only equal or not equal. It cannot say "unknown", so
a missing value (a failed external-address lookup) looked like a different network. Identity needs looser matching,
with wildcards, where identities that are not identical still compare equal. So the inputs to the hash, not the hash,
are the identity.

This applies wherever a fingerprint is used: networks and network interfaces. Devices already compare attributes.

### Matching

A snapshot belongs to an existing object when:
1. **no attribute known on both sides differs** - unknown matches anything; a known difference means a different object;
2. **they share a strong attribute:**
   - a network, by the link type of the interface it was seen through (decided 2026-11-03):
     - Ethernet and Wi-Fi: the gateway MAC. When none arrives within a few minutes (a gateway that never answers ARP),
       the gateway IP, address range and external address together - and the API and UI mark a network so identified;
     - tunnel, PPP, cellular - no gateway MAC to see: the address range, gateway IP and interface together;
     - no gateway at all (Hyper-V, WSL, a docker bridge): the address range and interface together;
     - host-internal, as the OS reports the interface (a docker bridge, a VM's host-only network): the interface alone,
       and of 1 only the link type applies - all seen through one is one network, whatever its addresses (WTF's rule
       before this design, kept);
   - a device: a MAC; for a device with only randomized MACs, stable attributes instead - host name with type, OS and
     open ports, SSDP UDN (open).
   - a network interface (decided 2026-12-02): the ID its operating system gives it - on Windows the adapter's GUID, on
     Linux and macOS its name. By 1, a different type or a different burned-in MAC makes another interface; a MAC
     software chose (docker's, a VM tap's, Wi-Fi's random one) and the interface's names may change. A MAC alone cannot
     identify one: two interfaces can share it (a Hyper-V external switch takes its NIC's; VM taps swap theirs by start
     order). So a USB adapter Windows sees anew in each USB port is a new interface in each, until a user merges them
     (decided 2026-12-03);
   - a host-internal network interface, as the OS reports it (a Hyper-V or VM switch's, loopback): its name, and its MAC
     is software's (decided 2026-12-03). Windows recreates a Hyper-V switch's adapter (Default Switch, WSL's) at times,
     with a new GUID and a new MAC - from Microsoft's block, 00:15:5d, so not marked locally administered - and names it
     for its switch.
3. **several objects qualify:** the one agreeing on the most attributes; on a tie, the oldest anchor (decided
   2026-12-01) - so a snapshot matching several equally (a hotspot seen with several carrier addresses, then with none)
   never makes a new object.
4. **missing values are filled in** on the object as they become known. A new network is anchored at once, without
   waiting for its external-address lookup (decided 2026-12-01): waiting would delay every new network, for the travel
   router's rare bad case (below).

**The automatic rules err toward splitting**: a wrong split costs a user merge; a wrong merge is much harder to see.

### IDs are anchors

Rollup regroups everything in the snapshots at every start, so a group can come out different from last time - after a
rule change, or a user's merge or split. An anchor is what keeps its ID: an ID stored with the keys it was first given
for (N1, with gateway MAC 00:00:5e:00:53:01).
- Each group takes the ID of the anchor whose keys it holds, so an ID - and the user settings stored under it -
  survives restarts and rule changes.
- Two groups become one, or two anchors for one thing (made by two peers at once): the older ID wins, the other becomes
  its alias, so a link holding it still works. Every instance applies the same rule, so all converge.
- A group splits: the part holding the anchor's keys keeps the ID; the other part gets a new one.
- Automatic anchors are kept apart from the user's own settings.

### User overrides

The automatic rules decide what is one object; the user corrects them:
- **Merge** - "these are the same thing": objects the rules kept apart become one.
- **Split** - "these are not the same thing": the reverse. Possible only because snapshots carry no identity. Whether,
  and how, the UI offers it: open.
- User rules beat automatic ones. Rollup re-runs over all the snapshots, so a correction applies to past history too,
  not only from then on.
- Names, notes, tags: stored by ID.

### Accepted risk: one router, two internet connections

A travel router (or a phone hotspot):
1. It keeps the same LAN wherever it goes - address range, gateway IP, gateway MAC. Home and a hotel differ only in
   their external address.
2. At the hotel, the captive portal blocks the external-address lookup. Nothing known on both sides differs, so the
   hotel's snapshots join the home network.
3. Once the lookup works, they split off, correctly.
4. The bad case: home never learned its own external address. Then the fill-in writes the hotel's into home's record.

Accepted: requiring a known external address would hide every network without internet.

## Aging

- **Coarsen time, never keys.** Recent buckets are fine, older ones coarse; two keys are never combined, so any rule
  can be re-run over all of history.
- Example tiers, to settle: every sample for a day or two; per-minute summaries (min, average, max, p95, loss) for about
  two weeks; hourly after that; for presence alone, eventually first and last seen.
- **Incidents keep their detail.** When a measurement crosses a threshold, the minutes around it keep full detail long
  after routine detail is summarized - bad periods are what someone looks at a month later.
- Keys not seen for months, with no user settings, may be dropped - how long they are kept is a retention setting.
- **Deterministic:** buckets on UTC boundaries, summaries computed from the data alone, so every peer ages a copy the
  same way. But a day, to a user, starts at local midnight - 7 pm in New York, on UTC boundaries. Stored buckets no
  coarser than an hour (15 minutes covers every time zone) let a view add up local days from them; whether daily
  summaries are needed at all, and on whose day: open.

## Measurements

Two kinds of data, handled differently:

| | Inventory | Measurements |
|---|---|---|
| What | what exists: devices, networks, interfaces, their attributes | latencies, Wi-Fi signal strength, DNS times, traffic |
| Volume | low; changes rarely | high: a sample every few seconds per series |
| Needs | identity (rollup); kept long | aging; meaning comes from lining up in time |

- A measurement series is labeled by attributes as seen ("ping RTT, from interface I to 192.168.0.1, MAC m") - like a
  snapshot, no identity. Rollup decides which device or network a series belongs to, so merges and rule changes regroup
  measurements too.
- **Probes follow the path out of each network**, so a fault can be located:

  | Hop | Probe | If only this one is bad |
  |---|---|---|
  | Link | Wi-Fi signal strength, link rate | Wi-Fi: distance, interference |
  | Gateway | ping the router | LAN or router |
  | ISP | ping the first hop past the router | the ISP's access line |
  | Internet | ping a few well-known hosts | upstream, routing |
  | DNS | time lookups against each configured server | DNS, not the network |

- Traffic: per-interface byte and packet counters are cheap (the OS keeps them). Per-device or per-connection traffic
  needs packet capture or the router's help (SNMP, NetFlow) - a much larger step. Kept short-term, or as high-level
  summaries.

## Peers

- **N instances, decentralized**: any instance collects any peer's snapshots and runs its own rollup over all of them.
- **Finding peers:** UPnP (SSDP - multicast, so the same LAN only), and the UI ("look here"). Peers tell each other
  every peer they know, so a peer on another network becomes known through the others.
- **Trust:** everyone, for now.
- Each snapshot carries its observer and a sequence number, so "everything from observer O after N" can be fetched from
  any peer, and fetching one snapshot twice is harmless.
- Anchors and user settings are shared too - small - and converge by the older-ID-wins rule.
- Identity across perspectives is where rollup matters most: one phone seen by two instances may share no attribute (a
  different random MAC per Wi-Fi network) - hence wildcard matching and stable non-MAC attributes.
- Two vantage points separate "the network is bad" from "this host's Wi-Fi is bad".

## Where the code stands (2026-12-04)

| Design | Today |
|---|---|
| Snapshots carry no identity | Discovery gives each object a per-run ID before storing: devices sharing a MAC are one, or an IP when one of them has no MAC (`FindMatchingDevice_`); networks with the same gateway IPs and address ranges are one (`genProperNetworkIDAndSeen`) |
| Stored by key, never overwritten | Snapshots as planned ("Step 2 in detail": `DeviceSnapshots`, `NetworkSnapshots`, `NetworkInterfaceSnapshots`, with the observer from `Instance`), written every 30 s - the only thing stored of what Discovery sees. The per-run records earlier builds stored (`Devices`, `Networks`, `NetworkInterfaces`) stay in their database, unread. A rollup's snapshots are its history: `GET /api/v1/{devices,networks,network-interfaces}/{id}/history`, a table on the UI's detail pages |
| Rollup recomputed from snapshots | Yes - `RolledUpDevices`, `RolledUpNetworks`, `RolledUpNetworkInterfaces` are rebuilt at each start from the stored snapshots, and take in Discovery's objects as their current snapshots (`GetCurrentDeviceSnapshots`, ...) at each fill |
| Identity is the attributes | Networks: yes, by the Matching rules (`Match_` in RolledUpNetworks.cpp), with Stroika 3.0d25's interface types; a network whose gateway MAC is not known yet waits up to 3 minutes for it. The API's `identifiedBy` names a network's strong attribute, and the UI marks one identified without its gateway MAC. Interfaces: yes, by the Matching rules (`Match_` in RolledUpNetworkInterfaces.cpp) |
| IDs are anchors | Automatic anchors, in their own tables, apart from user settings: a device anchor holds the first device's MAC set, a network or interface anchor the identity it was first seen with. Each starts an empty rollup, listed once something rolls into it. No aliases: two anchors' groups never become one |
| User overrides | User settings - names, notes, tags, merges. A network merge names the merged networks' IDs (`aggregateNetworks`; each then names the network it was merged into), gateway MACs, or the IDs of the interfaces it is seen through (`aggregateNetworkInterfaces`). No splits |
| Aging | None: every snapshot, and every anchor, is kept |
| Measurements | Interface link speeds and "seen" ranges (one per way of seeing); no latency or DNS data |
| Peers | None. Discovery searches for and listens to SSDP; WTF does not advertise itself |

## Migration

Today's behavior first, rebuilt on this design; new behavior after, each piece on its own. Every step is one or more
commits that each work alone.

1. **Identity by attributes; IDs as anchors.** Networks and interfaces stop using hashes; the automatic anchors move out
   of the user-settings tables; network merges are stated by attributes or ID, and the API's PATCH operations and help
   change with them. The automatic rule that makes one network of everything seen through one host-internal interface
   (a docker bridge, say) carries over. Built on Stroika 3.0d25, whose interface types the network rule (Matching) uses
   as they are: on Linux and macOS it reports every interface as Ethernet or Wi-Fi, so a VPN or docker bridge there
   takes the fallback - roughly right, which is enough (Goal). 3.0d26 renames the types and adds PPP, cellular and a
   host-internal flag: mapped into the rule at that upgrade.
2. **Snapshots with no identity.** Discovery stops merging devices on a shared IP alone, and stores rows keyed by
   attributes and observer: one row per key, per observer, per run. (One row per key for all time would lose the gaps
   between runs: a device away for two weeks would look seen throughout.) An adapter turns the rows into the per-key
   objects the rollup reads today, so most of the rollup code stays. Three commits - write the rows beside today's
   records, switch the rollup to read them, stop writing the old records - with old-versus-new comparison runs on two
   machines between them. Most of the risk is here: every discoverer in `Discovery/Devices.cpp` stores through
   `StoreMerged_`. The plan, "Step 2 in detail" below, puts the Discovery change in a commit of its own, first.
3. **The UI's "Aggregates" becomes a history list**, on the device, network and interface detail pages.

The stored format changes, so the database starts fresh, under a new default name (as `db-localDBDir-v2` did in
1.0d21). Nothing is carried across: no stored data is worth keeping yet (LGP, 2026-12-01).

**Effort** (estimated 2026-10-31, in an AI agent's working days: about 8 hours of its own work, builds and test runs
included, waits for review not). Review rounds set the calendar more than the work does.

| Step | Agent days | Review rounds |
|---|---|---|
| 1. Identity by attributes | ~1 | 2-3 |
| 2. Snapshots with no identity | 2-3 | 4-5 |
| 3. UI history list | ~0.5 | 1 |
| **Today's behavior** | **3.5-4.5** | **7-9** |

| New behavior, after | Agent days |
|---|---|
| Aging: time buckets, incidents kept in detail | 1-1.5 |
| Measurements: path probes, DNS timing, Wi-Fi signal, time-series storage, API | 2-3 |
| Measurement charts in the UI | 1-2 |
| Peers: advertising over SSDP, a peer API, exchanging snapshots and anchors, a peers page | 3-5 |
| Merge and split controls in the UI | 1-2 |

**Lost:**
- Today's stored data, names, notes and tags included.
- Opening one run's record. Today "Aggregates" links to each run's whole record (`/#/device/<id>`); it becomes a list of
  history rows - observer, attributes, when, and what was seen with it. The same information, organized by attributes
  rather than by run.
- The API's lookup of a per-run record by ID, and the `idIsPersistent` and `aggregatedBy` fields (`aggregatedBy` named a
  record's rollup). Only the UI's aggregate links use them.
- Some automatic merges that are right today: a phone that changes its random MAC but keeps its IP during one run is one
  device today, because Discovery merges on the IP. It becomes two until the stable-attribute rule exists (Matching).
- Merging networks by fingerprint through the API (`PATCH` of `/userOverrides/aggregateFingerprints`, in the API help's
  curl examples), or by an interface's fingerprint (`aggregateNetworkInterfacesMatching`, now `aggregateNetworkInterfaces`,
  naming interface IDs): scripts using them break.

**Kept:** every list, page, filter and sort; editing names, notes and tags; the device, network and interface details;
"seen" per way of seeing; ports, OS, icons and SSDP data; the API's shapes, but for `idIsPersistent` and `aggregatedBy`.

### Step 2 in detail (2026-12-03)

**One row per Discovery object per run, updated in place; a new row only when what identifies the object changes**
(decided 2026-12-03). Discovery assembles its objects as today - a device from what each discoverer finds, a network
from its interfaces' bindings - so no discoverer changes. Every 30 s the database thread updates each object's row, as
it updates today's record: its seen ranges, and its latest values. Only a change in its key - a new MAC, a new external
address - starts a new row, and the old one ends there; not a key that only adds or loses what is not known (a gateway
MAC that ARP gives a moment later, an external address a lookup failed to get, a MAC for a device found first by its IP).
How often an object was seen is not kept. (A row per
discoverer sighting is the design taken literally, but means rewriting every discoverer: not now.)

**Keys** are what identifies an object; everything else is carried, taking the latest value - state, not identity
(link speeds and the like become measurements later):

| Row | Key | Carried |
|---|---|---|
| Interface | platform ID, type, hardware address, name, description | status, link speeds, Wi-Fi details, bindings, gateways, DNS servers |
| Network | address ranges, gateways, gateway MACs, external addresses, the interfaces it is seen through | names, DNS servers, geolocation, ISP |
| Device | its MACs - its IPs if it has none | IPs, names, types, open ports, OS, manufacturer, icon, presentation URL, SSDP data; the networks and interfaces it was seen on (gathered) |

Every row holds its observer - this instance, a GUID made with the database (peers will name it) - and the run, a GUID
made at each start, so the gaps between runs show. Seen ranges are cut to the row's life.

**Discovery stops merging devices on a shared IP alone** (`FindMatchingDevice_`): a sighting joins a device that shares
a MAC with it, or an IP when one of the two has no MAC - the rollup's own rule (`ShouldRollup_`). Two devices with
different MACs on one IP stay two (Lost, above: the phone with a new random MAC).

**A network stays one per address range**, however many interfaces see it (a laptop's Wi-Fi and Ethernet on one LAN),
as Discovery makes them today: so the network a device was on is never ambiguous.

**A row's ID is a GUID made with it**, so to the rollup rows look like today's records, and its code stays; the UI's
Aggregates links open a row until step 3 replaces them. The rollup takes in Discovery's objects as their current rows -
with the rows' IDs, before the database thread stores them - so it is as current as today. A device row names the rows
of the networks and interfaces current when it was written. A row is stored as today's record - a `Model.h` object -
wrapped with its observer and run, so the API's types do not change.

**Commits**, each working alone:
1. Discovery: no device merge on a shared IP alone. Compare device counts before and after, on protagoras and medusa.
2. Write rows beside today's records - new collections, in the backup too; nothing reads them yet. Check every record's
   attributes against the rows.
3. The rollup, and the API's lookup of a raw record by ID, read rows; a new default database (`db-localDBDir-v5`).
   Compare old and new side by side on two machines (each on its own port and database): devices, networks and
   interfaces, matched by attributes.
4. Stop writing records.

## Open questions

Each names the step that needs it settled.

- **Devices with only randomized MACs** (matching on stable attributes, after step 2): which stable attributes, and how
  strong.
- **Aging** (Aging): bucket sizes and retention; daily summaries, and on whose day; what a device's history should show
  a month or a year later.
- **Storage** (Measurements): measurements as time series (SQLite tables, say) beside today's document collections.
- **UI** (merge and split controls): merges, splits.
- **A tunnel seen by two peers** (Peers): its identity includes the observer's interface, so two instances on one VPN
  see two networks - right for a host-internal network, likely wrong for a shared VPN.
- **Peer protocol** (Peers): transport and API.
