/**
 *  Shows how a network is doing now. The judging is the backend's (GET /api/v1/networks/{id}/health: each hop and
 *  watched device against its own usual round trip); here are the layers the watched devices are in (wired, access points,
 *  Wi-Fi), the colors, and the bursts of the last hour for a sparkline, from the samples (GET .../measurements/recent). What
 *  to say of it all is in DayInWords.
 */
import { DeviceConnection, IDevice, IPings } from 'src/models/device/IDevice';
import {
  HealthStatus,
  IMeasurementRecent,
  INetworkHealth,
  INetworkPastHealth,
  IProbedHealth,
  MeasurementKind,
} from 'src/models/IMeasurements';
import { INetwork } from 'src/models/network/INetwork';

// The hops on the way out, then DNS - which is not one, but is judged as they are
export type HopKind = 'Gateway' | 'ISP' | 'Internet' | 'DNS';
export const kHops: HopKind[] = ['Gateway', 'ISP', 'Internet', 'DNS'];

// Probes further apart than this are in different bursts
const kBurstGapMS_ = 60 * 1000;

export interface ISample {
  t: number; // ms since the epoch
  value: number | null; // null: not answered
}

// The samples of every series of kind, in time order
export function samplesOf(
  recent: IMeasurementRecent[],
  kind: MeasurementKind
): ISample[] {
  const result: ISample[] = [];
  for (const r of recent.filter((r) => r.series.kind === kind)) {
    const start = Date.parse(r.start);
    r.seconds.forEach((s, i) =>
      result.push({ t: start + s * 1000, value: r.values[i] })
    );
  }
  return result.sort((a, b) => a.t - b.t);
}

// Samples in groups: a new group where the gap to the one before is over maxGapMS
export function groupByGaps(samples: ISample[], maxGapMS: number): ISample[][] {
  const result: ISample[][] = [];
  samples.forEach((s, i) => {
    if (i === 0 || s.t - samples[i - 1].t > maxGapMS) {
      result.push([]);
    }
    result[result.length - 1].push(s);
  });
  return result;
}

function median_(vs: number[]): number | undefined {
  if (vs.length === 0) {
    return undefined;
  }
  const sorted = [...vs].sort((a, b) => a - b);
  const m = Math.floor(sorted.length / 2);
  return sorted.length % 2 === 1 ? sorted[m] : (sorted[m - 1] + sorted[m]) / 2;
}

export interface IBurst {
  t: number; // its first probe's: ms since the epoch
  roundTripMS: number | null; // the median answered; null if none was
  probes: number;
  lost: number; // how many probes were not answered
}

// Each burst of the last hour of the series of kind (of watched devices, those probing targets, together), oldest first
export function burstsOf(
  recent: IMeasurementRecent[],
  kind: MeasurementKind,
  targets?: string[]
): IBurst[] {
  const samples = samplesOf(
    recent.filter(
      (r) =>
        targets === undefined ||
        (r.series.target !== undefined && targets.includes(r.series.target))
    ),
    kind
  );
  return groupByGaps(samples, kBurstGapMS_).map((b) => ({
    t: b[0].t,
    roundTripMS:
      median_(b.flatMap((s) => (s.value === null ? [] : [s.value]))) ?? null,
    probes: b.length,
    lost: b.filter((s) => s.value === null).length,
  }));
}

// ms: a usual round trip under this is taken to be over a wire alone. Wired devices usually answer in well under a
// millisecond, and Wi-Fi ones in over ten.
const kWiredBelowMS_ = 2.5;

// Only the usual round trip says: a device on Wi-Fi now and then answers as fast as a wired one. The backend gives none
// until it has measured the device for a day.
function answersAsWired_(h: IProbedHealth | undefined): boolean | undefined {
  return h?.usual === undefined ? undefined : h.usual < kWiredBelowMS_;
}

// ms, of a device's latest pings: only one on a wire ever answers in under the first; and only one on Wi-Fi now and then
// takes over the last, while one on a wire hardly ever takes over the middle one
const kOnlyWiredBelowMS_ = 0.5;
const kMostlyWiredBelowMS_ = 5;
const kOnlyWiFiAboveMS_ = 10;

const kCertainties_ = ['almost certainly', 'probably', 'perhaps'] as const; // the surest first
type Certainty_ = (typeof kCertainties_)[number];

function pingTimeText_(ms: number): string {
  return ms < 0.1 ? 'under 0.1' : ms.toFixed(ms < 10 ? 1 : 0);
}

interface IPingsGuess_ {
  wired: boolean;
  certainty: Certainty_;
  why: string;
}

// Wired or Wi-Fi, from the latest pings of one address: none if it answered none
function guessFromPings_(p: IPings): IPingsGuess_ | undefined {
  if (p.min === undefined || p.p90 === undefined) {
    return undefined;
  }
  const wired = p.min < kOnlyWiredBelowMS_ || p.p90 < kMostlyWiredBelowMS_;
  const clear = wired ? p.min < kOnlyWiredBelowMS_ : p.p90 >= kOnlyWiFiAboveMS_;
  const [from, to] = [pingTimeText_(p.min), pingTimeText_(p.p90)];
  // Wi-Fi takes more answers, as only a wire gives a very quick one, but anything can give a slow one
  return {
    wired,
    certainty:
      clear && p.answered >= (wired ? 5 : 10)
        ? 'almost certainly'
        : clear || p.answered >= 10
        ? 'probably'
        : 'perhaps',
    why: `it answered ${p.answered} of ${p.sent} pings, ${
      from === to ? `in ${from}` : `most in ${from} to ${to}`
    } ms`,
  };
}

// The layer a device's pings put one of its addresses in - none if they do not make it clear
export function layerFromPings(
  device: IDevice | undefined,
  address: string
): LayerKind | undefined {
  const pings = device?.pings?.[address];
  const g = pings && guessFromPings_(pings);
  return g?.certainty === 'almost certainly'
    ? g.wired
      ? 'Wired'
      : 'WiFi'
    : undefined;
}

// Whether this machine reaches its router as over a wire all the way. If not - e.g. a wire to a mesh's satellite - every round
// trip has something slower in it, and tells little of the device pinged. The router's own pings can show it even where its
// usual round trip is long, as when this machine is busy.
function routerAnswersAsWired_(
  health: INetworkHealth,
  pingsSay: (h: IProbedHealth) => LayerKind | undefined
): boolean {
  const g = health.hops.find((h) => h.kind === 'Gateway');
  return (
    g !== undefined &&
    (pingsSay(g) === 'Wired' ||
      (g.usual ?? g.soFar ?? g.roundTrip ?? Infinity) < kWiredBelowMS_)
  );
}

// How this machine itself is on the network: by a wire, by Wi-Fi, or both
export interface IOwnLink {
  wired: boolean;
  wifi?: {
    signalPercent?: number;
    receiveBitsPerSecond?: number;
    bursts: IBurst[]; // to the router, over the Wi-Fi
  };
}

export function ownLink(
  recent: IMeasurementRecent[],
  health: INetworkHealth | undefined
): IOwnLink {
  const interfaces = (...kinds: MeasurementKind[]) =>
    new Set(
      recent
        .filter((r) => kinds.includes(r.series.kind))
        .flatMap((r) => r.series.interfaces ?? [])
    );
  const wifi = interfaces('WiFi-Signal-Quality', 'WiFi-Receive-Rate');
  const toRouter = [...interfaces('Gateway')];
  // the Wi-Fi's readings come at once, the first pings minutes after WTF starts: till then, the router's usual tells
  const wired =
    toRouter.length > 0
      ? toRouter.some((i) => !wifi.has(i))
      : health !== undefined && routerAnswersAsWired_(health, () => undefined);
  if (wifi.size === 0) {
    return { wired };
  }
  // the last 5 minutes: a link rate changes from one reading to the next
  const lately = (kind: MeasurementKind) =>
    median_(
      samplesOf(recent, kind)
        .slice(-30)
        .flatMap((s) => (s.value === null ? [] : [s.value]))
    );
  // timed over each link apart only where there are several
  const overWiFi = recent.filter(
    (r) =>
      r.series.kind === (wired ? 'Gateway-By-Link' : 'Gateway') &&
      (r.series.interfaces ?? []).some((i) => wifi.has(i))
  );
  return {
    wired,
    wifi: {
      signalPercent: lately('WiFi-Signal-Quality'),
      receiveBitsPerSecond: lately('WiFi-Receive-Rate'),
      bursts: burstsOf(overWiFi, wired ? 'Gateway-By-Link' : 'Gateway'),
    },
  };
}

// An address as a number, without its first byte: an access point's radios often differ from its wired port there, by
// the "locally administered" bit
function addressNumber_(hardwareAddress: string): number {
  return parseInt(hardwareAddress.split(':').slice(1).join(''), 16);
}

// Makers of access points - who make much else too - and names access points go by
const kAccessPointMakers_ =
  /tp-?link|netgear|ubiquiti|eero|asus|linksys|belkin|d-?link|google|ruckus|aruba|zyxel|mikrotik|routerboard|cisco|meraki|huawei|avm|engenius|cambium|mercusys|tenda|xiaomi/i;
const kAccessPointNames_ =
  /archer|deco|easymesh|\bmesh|orbi|nighthawk|eero|unifi|\bu[67]-|\buap|velop|zenwifi|\brt-a[cx]|amplifi|\bw?ap-?\d|access.?point|wi-?fi/i;

// The devices taken to be access points, by ID, each with why: those that say so over SSDP; those whose maker and name both
// suggest it; and the one this machine's Wi-Fi is connected to - its address there (its BSSID) is within a few numbers of its
// wired port's, as a maker numbers one box's ports in a row. {host} in a why is the machine WTF runs on.
function guessAccessPoints_(
  devices: IDevice[],
  recent: IMeasurementRecent[]
): Map<string, string> {
  const kNear = 16;
  const result = new Map<string, string>();
  for (const d of devices) {
    if (
      (d.type ?? []).includes('Network-Infrastructure') &&
      !(d.type ?? []).includes('Router')
    ) {
      result.set(d.id, 'the device says it is network equipment');
    } else if (
      kAccessPointMakers_.test(
        `${d.manufacturer?.shortName ?? ''} ${d.manufacturer?.fullName ?? ''}`
      ) &&
      (d.names ?? []).some((n) => kAccessPointNames_.test(n.name))
    ) {
      result.set(d.id, 'its maker and name suggest it');
    }
  }
  const bssids = new Set(
    recent.flatMap((r) =>
      r.series.kind === 'WiFi-Signal-Quality' && r.series.targetHardwareAddress
        ? [r.series.targetHardwareAddress]
        : []
    )
  );
  for (const bssid of bssids) {
    const near = devices
      .flatMap((d) =>
        Object.values(d.attachedNetworks ?? {})
          .flatMap((n) => n.hardwareAddresses ?? [])
          .map((a) => ({
            id: d.id,
            distance: Math.abs(addressNumber_(a) - addressNumber_(bssid)),
          }))
      )
      .filter((x) => x.distance <= kNear)
      .sort((x, y) => x.distance - y.distance);
    if (near.length > 0) {
      result.set(near[0].id, 'the Wi-Fi of {host} is connected to it');
    }
  }
  return result;
}

// The devices taken to be access points: the user's word (their Connection), or else the guess
export function accessPoints(
  devices: IDevice[],
  recent: IMeasurementRecent[]
): Set<string> {
  const result = new Set(guessAccessPoints_(devices, recent).keys());
  for (const d of devices) {
    if (d.userOverrides?.connection === 'Access-Point') {
      result.add(d.id);
    } else if (d.userOverrides?.connection !== undefined) {
      result.delete(d.id);
    }
  }
  return result;
}

// What WTF makes of a device's connection by itself, and why. The words follow "WTF guesses X, certainty: " or "WTF cannot
// tell: "
export interface IConnectionGuess {
  connection?: DeviceConnection; // none: it cannot tell
  certainty?: Certainty_;
  why: string;
}

// A network, with what WTF measured there
export interface IMeasuredNetwork {
  id: string;
  health: INetworkHealth;
  recent: IMeasurementRecent[];
  justStarted?: boolean; // WTF began measuring it only minutes ago
}

// From how soon it answers pings on a network
function guessFromTimes_(
  device: IDevice,
  network: IMeasuredNetwork,
  devices: IDevice[]
): IConnectionGuess {
  const own = ownLink(network.recent, network.health);
  const gateway = network.health.hops.find((h) => h.kind === 'Gateway');
  const pingsSay = (h: IProbedHealth) => {
    const address = h.targets?.[0] ?? '';
    const at = devices.find((d) =>
      d.attachedNetworks?.[network.id]?.localAddresses?.includes(address)
    );
    return layerFromPings(at, address);
  };
  const slowToAll =
    own.wired && !routerAnswersAsWired_(network.health, pingsSay);
  const addresses = device.attachedNetworks?.[network.id]?.localAddresses ?? [];
  const pings = addresses.flatMap((a) => device.pings?.[a] ?? []);
  const guesses = pings
    .flatMap((p) => {
      const g = guessFromPings_(p);
      return g && (g.wired || !slowToAll) ? [g] : [];
    })
    .sort(
      (a, b) =>
        kCertainties_.indexOf(a.certainty) - kCertainties_.indexOf(b.certainty)
    );
  if (guesses.length > 0) {
    const surest = guesses[0];
    // both only if each is clear, as a guess less sure may just be wrong
    const other = guesses.find(
      (g) => g.wired !== surest.wired && g.certainty === 'almost certainly'
    );
    return {
      connection: other ? 'Both' : surest.wired ? 'Wired' : 'Wi-Fi',
      certainty: surest.certainty,
      why: other
        ? `${surest.why}; at its other address, ${other.why}`
        : surest.why,
    };
  }
  if (!own.wired) {
    return {
      why: own.wifi
        ? 'it measures from {host}, which is on Wi-Fi itself, so ping times say nothing of the device'
        : 'it measures from {host}, and does not know how that is connected',
    };
  }
  if (slowToAll) {
    return { why: 'your router answers too slowly for ping times to say' };
  }
  const probed = [gateway, ...(network.health.watchedDevices ?? [])].filter(
    (h) => h?.targets?.some((t) => addresses.includes(t))
  );
  const usuals = probed.flatMap((h) =>
    h?.usual === undefined ? [] : [h.usual]
  );
  if (usuals.length === 0) {
    return {
      why:
        pings.length > 0
          ? 'the device has not answered a ping lately'
          : 'it has not pinged the device yet - Inspect does so now',
    };
  }
  const wired = usuals.filter((u) => u < kWiredBelowMS_).length;
  return {
    connection:
      wired === usuals.length ? 'Wired' : wired === 0 ? 'Wi-Fi' : 'Both',
    certainty: 'probably',
    why: `the device usually answers a ping in ${usuals
      .map((u) => u.toFixed(1))
      .join(' and ')} ms`,
  };
}

// The guess for a device, whatever the user says it is, from the networks it is on. hostID: the machine WTF runs on.
// devices: those known, as an access point is found by comparing them.
export function guessConnection(
  device: IDevice,
  hostID: string,
  networks: IMeasuredNetwork[],
  devices: IDevice[]
): IConnectionGuess {
  const measured = networks.filter((n) => n.health.status !== 'None');
  if (measured.length === 0) {
    return {
      why: networks.some((n) => n.justStarted)
        ? "it has just started measuring the device's network (first results within about 5 minutes)"
        : "it has not measured the device's network lately",
    };
  }
  if (device.id === hostID) {
    const links = measured.map((n) => ownLink(n.recent, n.health));
    const wired = links.some((l) => l.wired);
    const wifi = links.some((l) => l.wifi);
    return {
      connection: wired && wifi ? 'Both' : wifi ? 'Wi-Fi' : 'Wired',
      why: 'it runs on this device',
    };
  }
  for (const n of measured) {
    const why = guessAccessPoints_(devices, n.recent).get(device.id);
    if (why) {
      return { connection: 'Access-Point', why };
    }
  }
  const guesses = measured.map((n) => guessFromTimes_(device, n, devices));
  return guesses.find((g) => g.connection) ?? guesses[0];
}

// What is wrong with something in trouble. One that is slow, and loses pings too, has two.
export interface ITrouble {
  what:
    | 'slow'
    | 'losing pings'
    | 'losing lookups' // DNS's probes are no pings
    | 'down'
    | 'access point down'; // while others answer
  status: HealthStatus; // Slow, Bad or Down: how bad that is
}
export interface IJudged {
  status: HealthStatus;
  troubles: ITrouble[]; // none unless it is in trouble
}

// Of one thing probed. An older WTF agent does not say which trouble it is: it is taken to be slow.
export function troublesOf(h?: IProbedHealth): ITrouble[] {
  if (h === undefined || !inTrouble(h.status)) {
    return [];
  }
  if (h.status === 'Down') {
    return [{ what: 'down', status: 'Down' }];
  }
  const { roundTripTrouble, lossTrouble } = h;
  const result: ITrouble[] = [];
  if (roundTripTrouble || !lossTrouble) {
    result.push({ what: 'slow', status: roundTripTrouble ?? h.status });
  }
  if (lossTrouble) {
    const what = h.kind === 'DNS' ? 'losing lookups' : 'losing pings';
    result.push({ what, status: lossTrouble });
  }
  return result;
}

// The parts of the network past this machine's router, on its own side: each rests on the one before
export type LayerKind = 'Wired' | 'AccessPoints' | 'WiFi' | 'NotKnown';

// The watched devices in one of them, judged together
export interface ILayer extends IJudged {
  kind: LayerKind;
  devices: IProbedHealth[];
  summary: string;
}

function judgeLayer_(kind: LayerKind, devices: IProbedHealth[]): ILayer {
  const count = (...statuses: HealthStatus[]) =>
    devices.filter((d) => statuses.includes(d.status)).length;
  const answered = count('Normal', 'Slow', 'Bad');
  const slow = count('Slow', 'Bad');
  const down = count('Down');

  let status: HealthStatus = answered > 0 ? 'Normal' : 'None';
  if (kind === 'NotKnown') {
    status = 'None'; // they may share nothing: not judged together
  } else if (kind === 'AccessPoints' && down > 0) {
    status = answered > 0 ? 'Bad' : 'Down'; // always on, so one not answering is trouble
  } else if (
    // One slow device may have trouble of its own: it takes two, and half of those answering, to blame what they share.
    // An access point is itself what others share. A device not answering may be off or asleep: it is only mentioned.
    slow > 0 &&
    slow * 2 >= answered &&
    (answered >= 2 || kind === 'AccessPoints')
  ) {
    status = count('Bad') * 2 >= answered ? 'Bad' : 'Slow';
  }

  // What to say is wrong with it: the trouble that more of the devices have - both, if equally many have each. Both too if
  // the layer is Bad, but that trouble is not: then the other is what makes it so.
  const theirs = devices.flatMap(troublesOf);
  const each = (['slow', 'losing pings'] as const)
    .map((what) => theirs.filter((t) => t.what === what))
    .filter((ts) => ts.length > 0);
  const most = Math.max(...each.map((ts) => ts.length));
  const main = each.filter((ts) => ts.length === most);
  const hasBad = (ts: ITrouble[]) => ts.some((t) => t.status === 'Bad');
  const troubles: ITrouble[] = !inTrouble(status)
    ? []
    : status === 'Down'
    ? [{ what: 'down', status }]
    : kind === 'AccessPoints' && down > 0
    ? [{ what: 'access point down', status }]
    : (status === 'Bad' && !main.some(hasBad) ? each : main).map((ts) => ({
        what: ts[0].what,
        status: status === 'Bad' && hasBad(ts) ? 'Bad' : 'Slow',
      }));

  const parts: string[] = [];
  if (slow > 0) {
    const whats = each.map((ts) => ts[0].what).join(' or ');
    parts.push(`${slow} of ${answered} ${whats}`);
  } else if (answered > 0) {
    parts.push(
      `${answered > 1 && down === 0 ? 'all ' : ''}${answered} as usual`
    );
  }
  if (down > 0) {
    parts.push(`${down} not answering`);
  }
  return {
    kind,
    devices,
    status,
    troubles,
    summary:
      parts.join(', ') ||
      (devices.length > 0 ? 'not measured' : 'no device watched'),
  };
}

/*
 *  The watched devices by layer: the one known has, or else a guess, from ping times, of wired or Wi-Fi - the device's own
 *  pings (pingsSay), or its usual round trip. That needs this machine on a wire, and its router answering as over one.
 */
export function layersOf(
  health: INetworkHealth,
  own: IOwnLink,
  known: (h: IProbedHealth) => LayerKind | undefined,
  pingsSay: (h: IProbedHealth) => LayerKind | undefined
): Record<LayerKind, ILayer> {
  const canGuess = own.wired && routerAnswersAsWired_(health, pingsSay);
  const guess = (h: IProbedHealth): LayerKind => {
    if (!canGuess) {
      return 'NotKnown';
    }
    const wired = answersAsWired_(h);
    return (
      pingsSay(h) ??
      (wired === undefined ? 'NotKnown' : wired ? 'Wired' : 'WiFi')
    );
  };
  const kindOf = (h: IProbedHealth) => known(h) ?? guess(h);
  const judge = (kind: LayerKind) =>
    judgeLayer_(
      kind,
      (health.watchedDevices ?? []).filter((h) => kindOf(h) === kind)
    );
  return {
    Wired: judge('Wired'),
    AccessPoints: judge('AccessPoints'),
    WiFi: judge('WiFi'),
    NotKnown: judge('NotKnown'),
  };
}

export function inTrouble(s: HealthStatus): boolean {
  return s === 'Slow' || s === 'Bad' || s === 'Down';
}

// The worst - the first of those, if several are as bad
function worst_(of: IJudged[]): IJudged {
  const worstFirst = ['Down', 'Bad', 'Slow', 'Normal'].flatMap((s) =>
    of.filter((x) => x.status === s)
  );
  return worstFirst[0] ?? { status: 'None', troubles: [] };
}

/*
 *  How each of the two layers is doing by itself: what is wrong is said of its part that is worst off. With this machine on
 *  Wi-Fi alone, its way to the router is the Wi-Fi's: while that is in trouble, nothing can be said of the base under it.
 */
export function statusesOf(
  health: INetworkHealth,
  layers: Record<LayerKind, ILayer>,
  own: IOwnLink
): { wifi: IJudged; base: IJudged } {
  const hopAt = (kind?: MeasurementKind) =>
    health.hops.find((h) => h.kind === kind);
  const wayOut = {
    status: health.status,
    troubles: troublesOf(hopAt(health.troubleAt)),
  };
  const others = [layers.AccessPoints, layers.WiFi];
  if (own.wired) {
    return { wifi: worst_(others), base: worst_([wayOut, layers.Wired]) };
  }
  const gateway = hopAt('Gateway');
  const toRouter = {
    status: gateway?.status ?? 'None',
    troubles: troublesOf(gateway),
  };
  return {
    wifi: worst_([toRouter, ...others]),
    base: inTrouble(toRouter.status) ? worst_([]) : wayOut,
  };
}

// How something was doing in a quarter of an hour of the past (HealthStrip)
export interface IPastBlock extends IJudged {
  start: number; // ms since the epoch
  end: number;
  text: string; // when, and what was wrong
  health?: INetworkHealth; // what it was judged from - none if nothing was measured
}

// ms since the epoch
export interface ITimes {
  from: number;
  to: number;
}

// One of several days shown together
export interface IDayBlocks extends ITimes {
  name: string;
  blocks?: IPastBlock[]; // none if not judged, or not known yet
}
// The part of a day that a chart is zoomed to, given in % of the day
export function zoomedTo(
  day: ITimes,
  zoom: { start: number; end: number }
): ITimes {
  const length = day.to - day.from;
  return {
    from: day.from + (length * zoom.start) / 100,
    to: day.from + (length * zoom.end) / 100,
  };
}

// When WTF first saw a network (ms since the epoch): it measured nothing there before then
export function measuringSince(network?: INetwork): number | undefined {
  return network?.seen?.lowerBound?.getTime();
}

// Whether that was less than ms ago
export function measuringFor(
  network: INetwork | undefined,
  ms: number
): boolean {
  const since = measuringSince(network);
  return since !== undefined && Date.now() - since < ms;
}

// This soon after, the first results and the first of the past may still be on their way: WTF measures every 5 minutes
export const kJustStartedMS = 10 * 60 * 1000;

// The last 24 hours in blocks, the last still in progress - or those of span, up to now: judge says how one's health was, and
// what of it is worth saying. now: the health now, which is that last one's - so it always agrees with what is said beside it.
// since: when WTF began measuring the network (measuringSince).
export function pastBlocks(
  past: INetworkPastHealth[],
  now: INetworkHealth,
  judge: (h: INetworkHealth) => IJudged & { text: string },
  span?: ITimes,
  since?: number
): IPastBlock[] {
  const kBlockMS = 15 * 60 * 1000;
  const byStart = new Map<number, INetworkHealth>(
    past.map((h) => [Date.parse(h.when.lowerBound), h])
  );
  const last = Math.floor(Date.now() / kBlockMS) * kBlockMS;
  byStart.set(last, now);
  const timeText = (t: number) =>
    new Date(t).toLocaleTimeString([], { hour: 'numeric', minute: '2-digit' });
  const upTo = last + kBlockMS;
  const { from, to } = span ?? { from: upTo - 24 * 60 * 60 * 1000, to: upTo };
  const kBlocks = Math.max(0, (Math.min(to, upTo) - from) / kBlockMS);
  return Array.from({ length: kBlocks }, (_, i) => {
    const start = from + i * kBlockMS;
    const end = start + kBlockMS;
    const when =
      start === last ? 'Now' : `${timeText(start)} to ${timeText(end)}`;
    const health = byStart.get(start);
    if (health === undefined) {
      const why =
        since !== undefined && end <= since
          ? 'before WTF was measuring this network'
          : 'not measured';
      const text = `${when}: ${why}`;
      return { start, end, status: 'None', troubles: [], text };
    }
    const { status, troubles, text } = judge(health);
    return { start, end, status, troubles, text: `${when}: ${text}`, health };
  });
}

// A network's first day: WTF does not know yet what is usual there
export function stillLearning(health: INetworkHealth): boolean {
  const hops = health.hops.filter((h) => h.status !== 'None');
  return hops.length > 0 && hops.every((h) => h.usual === undefined);
}

// Quasar's color for a status
export function statusColor(s: HealthStatus | undefined): string {
  switch (s) {
    case 'Normal':
      return 'positive';
    case 'Slow':
      return 'warning';
    case 'Bad':
    case 'Down':
      return 'negative';
    default:
      return 'grey';
  }
}
