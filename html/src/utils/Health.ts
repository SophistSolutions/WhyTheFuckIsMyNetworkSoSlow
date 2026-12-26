/**
 *  Shows how a network is doing now. The judging is the backend's (GET /api/v1/networks/{id}/health: each hop and
 *  watched device against its own usual round trip); here are the layers the watched devices are in (wired, access points,
 *  Wi-Fi), the verdict's words, the colors, and the bursts of the last hour for a sparkline, from the samples
 *  (GET .../measurements/recent).
 */
import { DeviceConnection, IDevice } from 'src/models/device/IDevice';
import {
  HealthStatus,
  IMeasurementRecent,
  INetworkHealth,
  INetworkPastHealth,
  IProbedHealth,
  MeasurementKind,
} from 'src/models/IMeasurements';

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

// How this machine itself is on the network: by a wire, by Wi-Fi, or both
export interface IOwnLink {
  wired: boolean;
  wifi?: {
    signalPercent?: number;
    receiveBitsPerSecond?: number;
    bursts: IBurst[]; // to the router, over the Wi-Fi
  };
}

export function ownLink(recent: IMeasurementRecent[]): IOwnLink {
  const interfaces = (...kinds: MeasurementKind[]) =>
    new Set(
      recent
        .filter((r) => kinds.includes(r.series.kind))
        .flatMap((r) => r.series.interfaces ?? [])
    );
  const wifi = interfaces('WiFi-Signal-Quality', 'WiFi-Receive-Rate');
  const wired = [...interfaces('Gateway')].some((i) => !wifi.has(i));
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
// wired port's, as a maker numbers one box's ports in a row. {host} in a why is the machine WTF runs on: shown by HostText.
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

// What WTF makes of a device's connection by itself, and why. The words follow "WTF guesses X: " or "WTF cannot tell: "
export interface IConnectionGuess {
  connection?: DeviceConnection; // none: it cannot tell
  why: string;
}

// A network, with what WTF measured there
export interface IMeasuredNetwork {
  id: string;
  health: INetworkHealth;
  recent: IMeasurementRecent[];
}

// From its usual round trip on a network, as layersOf does
function guessFromTimes_(
  device: IDevice,
  network: IMeasuredNetwork
): IConnectionGuess {
  const own = ownLink(network.recent);
  if (!own.wired) {
    return {
      why: own.wifi
        ? 'it measures from {host}, which is on Wi-Fi itself, so ping times say nothing of the device'
        : 'it measures from {host}, and does not know how that is connected',
    };
  }
  const gateway = network.health.hops.find((h) => h.kind === 'Gateway');
  if (answersAsWired_(gateway) === false) {
    return { why: 'your router answers too slowly for ping times to say' };
  }
  const addresses = device.attachedNetworks?.[network.id]?.localAddresses ?? [];
  const probed = [gateway, ...(network.health.watchedDevices ?? [])].filter(
    (h) => h?.targets?.some((t) => addresses.includes(t))
  );
  if (probed.length === 0 && !device.userOverrides?.watch) {
    return { why: 'it times only the devices you watch' };
  }
  const usuals = probed.flatMap((h) =>
    h?.usual === undefined ? [] : [h.usual]
  );
  if (usuals.length === 0 || gateway?.usual === undefined) {
    return { why: 'it needs a day of measurements first' };
  }
  const wired = usuals.filter((u) => u < kWiredBelowMS_).length;
  return {
    connection:
      wired === usuals.length ? 'Wired' : wired === 0 ? 'Wi-Fi' : 'Both',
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
    return { why: 'it is not measuring a network the device is on' };
  }
  if (device.id === hostID) {
    const links = measured.map((n) => ownLink(n.recent));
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
  const guesses = measured.map((n) => guessFromTimes_(device, n));
  return guesses.find((g) => g.connection) ?? guesses[0];
}

// The parts of the network past this machine's router, on its own side: each rests on the one before
export type LayerKind = 'Wired' | 'AccessPoints' | 'WiFi' | 'NotKnown';

// The watched devices in one of them, judged together
export interface ILayer {
  kind: LayerKind;
  devices: IProbedHealth[];
  status: HealthStatus; // Slow, Bad or Down: this layer is in trouble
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

  const parts: string[] = [];
  if (slow > 0) {
    parts.push(`${slow} of ${answered} slower than usual`);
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
    summary: parts.join(', ') || 'no device watched',
  };
}

/*
 *  The watched devices by layer: the one known has, or else a guess, from ping times, of wired or Wi-Fi. That needs this
 *  machine on a wire, and its router answering as over one: else every round trip has something slower in it, and tells
 *  nothing of the device.
 */
export function layersOf(
  health: INetworkHealth,
  own: IOwnLink,
  known: (h: IProbedHealth) => LayerKind | undefined
): Record<LayerKind, ILayer> {
  const canGuess =
    own.wired &&
    answersAsWired_(health.hops.find((h) => h.kind === 'Gateway')) === true;
  const guess = (h: IProbedHealth): LayerKind => {
    const wired = canGuess ? answersAsWired_(h) : undefined;
    return wired === undefined ? 'NotKnown' : wired ? 'Wired' : 'WiFi';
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

// The worst first
function worst_(statuses: HealthStatus[]): HealthStatus {
  return (
    (['Down', 'Bad', 'Slow', 'Normal'] as HealthStatus[]).find((s) =>
      statuses.includes(s)
    ) ?? 'None'
  );
}

/*
 *  How each of the two layers is doing by itself. With this machine on Wi-Fi alone, its way to the router is the Wi-Fi's:
 *  while that is in trouble, nothing can be said of the base under it.
 */
export function statusesOf(
  health: INetworkHealth,
  layers: Record<LayerKind, ILayer>,
  own: IOwnLink
): { wifi: HealthStatus; base: HealthStatus } {
  const toRouter =
    health.hops.find((h) => h.kind === 'Gateway')?.status ?? 'None';
  const others = [layers.AccessPoints.status, layers.WiFi.status];
  if (own.wired) {
    return {
      wifi: worst_(others),
      base: worst_([health.status, layers.Wired.status]),
    };
  }
  return {
    wifi: worst_([toRouter, ...others]),
    base: inTrouble(toRouter) ? 'None' : health.status,
  };
}

// How something was doing in a quarter of an hour of the past (HealthStrip)
export interface IPastBlock {
  start: number; // ms since the epoch
  end: number;
  status: HealthStatus;
  text: string; // when, and what was wrong
  health?: INetworkHealth; // what it was judged from - none if nothing was measured
}

// The last 24 hours in blocks, the last still in progress: judge says how one's health was, and what of it is worth
// saying. now: the health now, which is that last one's - so it always agrees with what is said beside it.
export function pastBlocks(
  past: INetworkPastHealth[],
  now: INetworkHealth,
  judge: (h: INetworkHealth) => { status: HealthStatus; text: string }
): IPastBlock[] {
  const kBlockMS = 15 * 60 * 1000;
  const kBlocks = 24 * 4;
  const byStart = new Map<number, INetworkHealth>(
    past.map((h) => [Date.parse(h.when.lowerBound), h])
  );
  const last = Math.floor(Date.now() / kBlockMS) * kBlockMS;
  byStart.set(last, now);
  const timeText = (t: number) =>
    new Date(t).toLocaleTimeString([], { hour: 'numeric', minute: '2-digit' });
  return Array.from({ length: kBlocks }, (_, i) => {
    const start = last - (kBlocks - 1 - i) * kBlockMS;
    const end = start + kBlockMS;
    const when =
      start === last ? 'Now' : `${timeText(start)} to ${timeText(end)}`;
    const health = byStart.get(start);
    if (health === undefined) {
      return { start, end, status: 'None', text: `${when}: not measured` };
    }
    const { status, text } = judge(health);
    return { start, end, status, text: `${when}: ${text}`, health };
  });
}

// A network's first day: WTF does not know yet what is usual there
export function stillLearning(health: INetworkHealth): boolean {
  const hops = health.hops.filter((h) => h.status !== 'None');
  return hops.length > 0 && hops.every((h) => h.usual === undefined);
}

// The verdict: where any trouble starts, in words, and how bad it is - the part in trouble nearest this machine, as all
// past it look slow too. The way out comes first: it is what most use of the network needs.
export function verdict(
  health: INetworkHealth,
  layers: Record<LayerKind, ILayer>,
  own: IOwnLink
): { text: string; status: HealthStatus } {
  if (health.status !== 'Normal') {
    return {
      text: hopsVerdictText_(health, layers, own),
      status: health.status,
    };
  }
  if (inTrouble(layers.Wired.status)) {
    return { text: 'Slow: your wired network', status: layers.Wired.status };
  }
  if (layers.AccessPoints.devices.some((d) => d.status === 'Down')) {
    return {
      text: 'An access point is not answering',
      status: layers.AccessPoints.status,
    };
  }
  // with this machine on Wi-Fi alone, an access point's round trip is mostly that Wi-Fi's
  if (own.wired && inTrouble(layers.AccessPoints.status)) {
    return {
      text: 'Slow: your access points',
      status: layers.AccessPoints.status,
    };
  }
  if (inTrouble(layers.WiFi.status)) {
    return { text: 'Slow: your Wi-Fi', status: layers.WiFi.status };
  }
  return {
    text: stillLearning(health) ? 'Normal so far' : 'Normal',
    status: 'Normal',
  };
}

// Which part between this machine and its router is slow, as far as the watched devices tell
function slowToRouterText_(
  layers: Record<LayerKind, ILayer>,
  own: IOwnLink
): string {
  if (!own.wired) {
    return own.wifi ? 'Slow: your Wi-Fi or router' : 'Slow: your Wi-Fi or LAN';
  }
  if (inTrouble(layers.Wired.status)) {
    return 'Slow: your wired network';
  }
  return layers.Wired.status === 'Normal'
    ? 'Slow: your router'
    : 'Slow: your wired network or router';
}

function hopsVerdictText_(
  health: INetworkHealth,
  layers: Record<LayerKind, ILayer>,
  own: IOwnLink
): string {
  const down = health.status === 'Down';
  switch (health.troubleAt) {
    case 'Gateway':
      return down
        ? 'Down: no answer from your router'
        : slowToRouterText_(layers, own);
    case 'ISP':
      return down
        ? 'Down: no answer from your ISP'
        : "Slow: your ISP's connection";
    case 'Internet':
      return down
        ? 'Down: no answer from the internet'
        : health.hops.find((h) => h.kind === 'ISP')?.status === 'None'
        ? 'Slow: beyond your router'
        : 'Slow: beyond your ISP';
    case 'DNS':
      return down
        ? 'DNS down: names are not found'
        : 'Slow: DNS (looking up names)';
  }
  return health.status === 'None' ? 'Not measured yet' : 'Normal';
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
