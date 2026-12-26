/**
 *  Measurements as charted: the day documents (GET /api/v1/measurements, or a device's or network's) made into series of
 *  intervals, and the last hour's samples (.../measurements/recent) into series of samples, each value in the unit it is
 *  shown in - for the Measurements page, and the device and network pages' chart.
 */
import { DateTime } from 'luxon';

import { IDevice } from 'src/models/device/IDevice';
import {
  IMeasurementDay,
  IMeasurementRecent,
  IMeasurementSeries,
  MeasurementKind,
} from 'src/models/IMeasurements';
import { INetwork } from 'src/models/network/INetwork';
import { GetNetworkName, SortNetworks } from 'src/models/network/Utils';
import {
  fetchAboutInfo,
  fetchAllDevices,
  fetchAllNetworks,
  fetchDevice,
  fetchNetworkInterfaces,
} from 'src/proxy/API';
import { kPublicHostOperators } from 'src/utils/PublicHosts';

// The kinds charted together, in the order listed
export const kProbedKinds: MeasurementKind[] = [
  'Gateway',
  'Gateway-By-Link',
  'Device',
  'ISP',
  'Internet',
];
export const kDNSKinds: MeasurementKind[] = ['DNS', 'DNS-Popular'];
export const kTrafficKinds: MeasurementKind[] = [
  'Bytes-Received',
  'Bytes-Sent',
];
export const kTroubleKinds: MeasurementKind[] = [
  'Errors',
  'Packets-Dropped',
  'TCP-Retransmits',
];

// Categorical colors, in a fixed order (validated for color-blind separation on white); a series past the 8th is gray
const kSeriesColors_ = [
  '#257de0',
  '#f47230',
  '#00b894',
  '#f2a600',
  '#ee7fac',
  '#008a17',
  '#6a4ce2',
  '#ec4647',
];
const kOtherColor_ = '#9c9c9c';

export function color(i: number): string {
  return kSeriesColors_[i] ?? kOtherColor_;
}
// a line in color c
export function inColor(c: string) {
  return { itemStyle: { color: c }, lineStyle: { color: c, width: 2 } };
}
export function colored(i: number) {
  return inColor(color(i));
}

// One interval of one series, in the series' unit
export interface IPoint {
  t: number; // the interval's start, in ms since the epoch
  intervalSeconds: number;
  tried: number;
  answered: number;
  min?: number;
  average?: number;
  max?: number;
  p95?: number;
  jitter?: number;
}

// One series: the intervals of its day documents in the time charted, in time order
export interface ISeries {
  id: string; // for the charts and tables
  kind: MeasurementKind;
  name: string;
  compactName?: string; // in the compact readout, if not name
  detail: string;
  interfaceName?: string;
  onGatewayNetwork: boolean; // on a network with a gateway: so not one inside this host (docker's, say)
  stored: IMeasurementSeries; // what it is stored as - the latest, of several drawn as one
  points: IPoint[];
}

// The UTC days (YYYY-MM-DD) the documents of the times from start to end are in
export function utcDaysOf(start: DateTime, end: DateTime): string[] {
  const result = new Set<string>();
  for (const t of [start, end.minus({ milliseconds: 1 })]) {
    const d = t.toUTC().toISODate();
    if (d !== null) {
      result.add(d);
    }
  }
  return [...result];
}

// What series are named by - without one, an ID or address is shown: the interfaces', by their IDs in lower case
// (fetchInterfaceNames); the watched devices', by each address they have (fetchDeviceNames); the networks', by each of
// their CIDRs (fetchNetworkNames); and the host's (fetchHost)
export interface INames {
  interfaces: Map<string, string>;
  devices: Map<string, string>;
  networks: Map<string, string>;
  host?: string;
}

// The interfaces' names, by their IDs in lower case, for the series read from them: without, their IDs are shown
export async function fetchInterfaceNames(): Promise<Map<string, string>> {
  const names = new Map<string, string>();
  try {
    for (const i of await fetchNetworkInterfaces()) {
      names.set(i.platformInterfaceID.toLowerCase(), i.friendlyName);
    }
  } catch {
    // shown by ID
  }
  return names;
}

// The devices' names, by each address they have, for the series probing a watched device: without, its address is shown
export async function fetchDeviceNames(): Promise<Map<string, string>> {
  try {
    return deviceNamesOf(await fetchAllDevices());
  } catch {
    return new Map(); // shown by address
  }
}
export function deviceNamesOf(devices: IDevice[]): Map<string, string> {
  const names = new Map<string, string>();
  for (const d of devices) {
    for (const a of Object.values(d.attachedNetworks ?? {})) {
      for (const address of a.localAddresses ?? []) {
        names.set(address, d.name);
      }
    }
  }
  return names;
}

// The networks' names, by each of their CIDRs - of two with one, the one seen last: without, the CIDR is shown
export async function fetchNetworkNames(): Promise<Map<string, string>> {
  try {
    return networkNamesOf(await fetchAllNetworks());
  } catch {
    return new Map(); // shown by CIDR
  }
}
export function networkNamesOf(networks: INetwork[]): Map<string, string> {
  const names = new Map<string, string>();
  for (const n of SortNetworks(networks)) {
    for (const a of n.networkAddresses) {
      if (!names.has(a)) {
        names.set(a, GetNetworkName(n));
      }
    }
  }
  return names;
}

// The machine WTF runs on, which every measurement is from: its device's ID and name - undefined until known
export async function fetchHost(): Promise<
  { id: string; name: string } | undefined
> {
  try {
    const id = (await fetchAboutInfo()).serverInfo.currentMachine.device;
    return id === undefined
      ? undefined
      : { id, name: (await fetchDevice(id)).name };
  } catch {
    return undefined;
  }
}

function seriesLabel_(
  s: IMeasurementSeries,
  names: INames
): Pick<ISeries, 'name' | 'compactName' | 'detail' | 'interfaceName'> {
  const addresses = s.networkAddresses ?? [];
  const network =
    addresses.map((a) => names.networks.get(a)).find((n) => n !== undefined) ??
    addresses.join(', ');
  const interfaceID = s.interfaces?.[0];
  const interfaceName =
    interfaceID === undefined
      ? undefined
      : names.interfaces.get(interfaceID.toLowerCase()) ?? interfaceID;
  const host = names.host ?? 'this host';
  switch (s.kind) {
    case 'Gateway':
      return { name: `Gateway ${s.target ?? ''}`, detail: network };
    case 'Gateway-By-Link':
      return {
        name: `Gateway ${s.target ?? ''} over ${interfaceName ?? '?'}`,
        detail: `one of ${host}'s links to ${network}`,
        interfaceName,
      };
    case 'Device': {
      const target = s.target ?? '';
      const name = names.devices.get(target);
      return {
        name: name ? `${name} (${target})` : target,
        detail: `watched, on ${network}`,
      };
    }
    case 'ISP':
      return {
        name: `ISP router ${s.target ?? ''}`,
        detail: `the first public address past the gateway, through ${network}`,
      };
    case 'Internet': {
      const target = s.target ?? '';
      const operator = kPublicHostOperators[target];
      return {
        name: operator ? `${target} (${operator})` : target,
        detail: `through ${network}`,
      };
    }
    case 'DNS':
      return {
        name: 'New names',
        detail: `made up, so no cache knows them, through ${network}`,
      };
    case 'DNS-Popular':
      return {
        name: 'Popular names',
        detail: `often cached, through ${network}`,
      };
    case 'WiFi-Signal-Quality':
    case 'WiFi-Receive-Rate':
    case 'WiFi-Transmit-Rate':
      return {
        name: s.ssid ?? interfaceName ?? 'Wi-Fi',
        detail: `${interfaceName ?? ''}, access point ${
          s.targetHardwareAddress ?? '?'
        }`,
        interfaceName,
      };
    case 'TCP-Retransmits':
      return {
        name: names.host ?? 'This host',
        detail: 'all its TCP connections',
      };
    default: {
      // read from an interface: named by its network too, which its name alone (br0, Ethernet) does not say
      const i = interfaceName ?? '?';
      return {
        name: network === '' ? i : `${i} · ${network}`,
        compactName: i,
        detail: `read from ${host}'s OS`,
        interfaceName,
      };
    }
  }
}

function valueAt_(column: (number | null)[] | undefined, i: number) {
  return column?.[i] ?? undefined;
}

// What is drawn as one line: what a stored series is, but a probed one by its network's addresses and gateways, not
// the interfaces it was seen through - so an interface joining that network (Wi-Fi beside Ethernet) does not start a new
// line, as it starts a new stored series; one by link is that interface's alone
function chartKey_(s: IMeasurementSeries): string {
  const set = (values?: string[]) => [...(values ?? [])].sort().join(',');
  return [
    s.kind,
    s.target ?? '',
    s.targetHardwareAddress ?? '',
    s.ssid ?? '',
    set(s.networkAddresses),
    set(s.gateways),
    [...kProbedKinds, ...kDNSKinds].includes(s.kind) &&
    s.kind !== 'Gateway-By-Link'
      ? ''
      : set(s.interfaces),
  ].join('|');
}

// The series of documents, with their intervals from start to end
export function seriesOfDays(
  documents: IMeasurementDay[],
  start: DateTime,
  end: DateTime,
  names: INames
): ISeries[] {
  const startMS = start.toMillis();
  const endMS = end.toMillis();
  const byKey = new Map<string, ISeries>();
  for (const d of documents) {
    const key = chartKey_(d.series);
    const s: ISeries = byKey.get(key) ?? {
      id: `s${byKey.size}`,
      kind: d.series.kind,
      ...seriesLabel_(d.series, names),
      onGatewayNetwork: (d.series.gateways ?? []).length > 0,
      stored: d.series,
      points: [],
    };
    byKey.set(key, s);
    const dayStart = DateTime.fromISO(d.day, { zone: 'utc' }).toMillis();
    (d.tried ?? []).forEach((tried, i) => {
      const t = dayStart + i * d.intervalSeconds * 1000;
      if (tried === null || t < startMS || t >= endMS) {
        return;
      }
      s.points.push({
        t,
        intervalSeconds: d.intervalSeconds,
        tried,
        answered: valueAt_(d.answered, i) ?? 0,
        min: valueAt_(d.min, i),
        average: valueAt_(d.average, i),
        max: valueAt_(d.max, i),
        p95: valueAt_(d.p95, i),
        jitter: valueAt_(d.jitter, i),
      });
    });
  }
  const result = [...byKey.values()];
  for (const s of result) {
    // in time order - and of two stored series drawn as one with an interval at the same time (the interfaces changed in
    // it), the one tried more
    s.points.sort((a, b) => a.t - b.t || b.tried - a.tried);
    s.points = s.points.filter((p, i, all) => i === 0 || all[i - 1].t !== p.t);
  }
  return result;
}

// One sample of a series' last hour, in the series' unit
export interface ISample {
  t: number; // when taken, in ms since the epoch
  value?: number; // none: not answered
}

// One series of the last hour: its samples, in time order
export interface IRecentSeries extends Omit<ISeries, 'points'> {
  samples: ISample[];
}

// The series of the last hour's samples, each drawn as one - as seriesOfDays draws the day documents'
export function seriesOfRecent(
  recent: IMeasurementRecent[],
  names: INames
): IRecentSeries[] {
  const byKey = new Map<string, IRecentSeries>();
  for (const r of recent) {
    const key = chartKey_(r.series);
    const s: IRecentSeries = byKey.get(key) ?? {
      id: `r${byKey.size}`,
      kind: r.series.kind,
      ...seriesLabel_(r.series, names),
      onGatewayNetwork: (r.series.gateways ?? []).length > 0,
      stored: r.series,
      samples: [],
    };
    byKey.set(key, s);
    const start = DateTime.fromISO(r.start).toMillis();
    r.seconds.forEach((seconds, i) =>
      s.samples.push({
        t: start + seconds * 1000,
        value: r.values[i] ?? undefined,
      })
    );
  }
  const result = [...byKey.values()];
  for (const s of result) {
    s.samples.sort((a, b) => a.t - b.t);
  }
  return result;
}

// A line through a series' samples, as ECharts data - each [time, value] with the sample's own value, for the readout -
// broken (a null) where samples are missing: a gap over three times the series' usual one (WTF not running, say)
export function sampleLineData(
  s: IRecentSeries,
  value: (v: number) => number
): { value: [number, number | null]; raw?: number }[] {
  const gaps = s.samples
    .slice(1)
    .map((x, i) => x.t - s.samples[i].t)
    .sort((a, b) => a - b);
  const usualGap = gaps[Math.floor(gaps.length / 2)] ?? 0;
  const result: { value: [number, number | null]; raw?: number }[] = [];
  s.samples.forEach((x, i) => {
    const previous = s.samples[i - 1];
    if (previous !== undefined && x.t - previous.t > 3 * usualGap) {
      result.push({ value: [previous.t + usualGap, null] });
    }
    result.push({
      value: [x.t, x.value === undefined ? null : value(x.value)],
      raw: x.value,
    });
  });
  return result;
}

// Of all, the series of kinds, in kinds' order, then by name
export function seriesOfKinds<S extends Pick<ISeries, 'kind' | 'name'>>(
  all: S[],
  kinds: MeasurementKind[]
): S[] {
  return all
    .filter((s) => kinds.includes(s.kind))
    .sort((a, b) =>
      a.kind !== b.kind
        ? kinds.indexOf(a.kind) - kinds.indexOf(b.kind)
        : a.name.localeCompare(b.name)
    );
}

export function lossPercent(p: IPoint): number {
  return p.tried === 0 ? 0 : ((p.tried - p.answered) * 100) / p.tried;
}

// A round-trip readout's value: the time v, and how many of the interval's probes were lost, if any
export function roundTripText(
  kind: MeasurementKind,
  p: IPoint,
  v: number | undefined
): string {
  const lost = p.tried - p.answered;
  const time = v === undefined ? 'no answer' : formatValue(kind, v);
  return lost > 0 ? `${time}, ${lost} of ${p.tried} lost` : time;
}

// Lost probes are marked in this red, the same on every chart: each line's own marks (its markPoint), so the legend
// hides them with their line - and a key in the legend, an empty series, a click on which hides or shows them all
// (keyShown, from EChart's legend event; no other chart of a group has the key, so its state is this chart's alone)
export const kLostColor = '#d50000';
export const kLostKeyID = 'lost';
export function lostKey(name: string, symbol = 'circle') {
  return {
    id: kLostKeyID,
    name,
    type: 'scatter',
    symbol,
    itemStyle: { color: kLostColor },
    data: [],
  };
}
export function keyShown(name: string, shown: Record<string, boolean>) {
  return shown[name] !== false;
}

// A chart's legend, the lost probes' key first: with many series it scrolls, and the key would be out of sight
// (series is in drawing order - the lines first, as the readout takes its time from the first)
export function legendWithKeyFirst(series: object[]) {
  const all = series as { id: string; name: string }[];
  const key = all.filter((s) => s.id === kLostKeyID).map((s) => s.name);
  return {
    top: 0,
    type: 'scroll',
    data: [
      ...key,
      ...new Set(all.map((s) => s.name).filter((n) => !key.includes(n))),
    ],
  };
}

// The lost probes of round-trip lines (each list's line drawn at value): a red mark on a line where an interval lost
// some - the bigger, the more it lost: by the square root, so that 1 lost of 20 differs from 5 - or, where it lost
// them all, with no time to mark, along the plot's top. markPointOf: a line's marks (none while the key hides them -
// a series merged keeps its markPoint, so none is an empty one); key: the legend's key, if any were lost; top: the y
// axis' max, for the marks along the top - none if there are none
export const kLostMarksName = 'Lost probes (the bigger, the more)';
export const kFailedLookupMarksName = 'Failed lookups (the bigger, the more)';
export function lossMarks(
  list: ISeries[],
  value: (p: IPoint) => number | undefined,
  shown: Record<string, boolean>,
  keyName = kLostMarksName
): {
  markPointOf: (s: ISeries) => object;
  key: object[];
  top?: number;
} {
  const lossy = (s: ISeries) => s.points.filter((p) => p.answered < p.tried);
  const any = list.some((s) => lossy(s).length > 0);
  const marked = any && keyShown(keyName, shown);
  let top: number | undefined;
  if (
    marked &&
    list.some((s) => lossy(s).some((p) => value(p) === undefined))
  ) {
    const values = list.flatMap((s) =>
      s.points.flatMap((p) => {
        const v = value(p);
        return v === undefined ? [] : [v];
      })
    );
    top = Math.max(1, Math.ceil(Math.max(0, ...values) * 1.15));
  }
  const markPointOf = (s: ISeries) => ({
    symbol: 'circle',
    silent: true,
    animation: false,
    label: { show: false },
    itemStyle: { color: kLostColor, borderColor: '#fff', borderWidth: 1 },
    data: !marked
      ? []
      : lossy(s).flatMap((p) => {
          const v = value(p) ?? top;
          return v === undefined
            ? []
            : [
                {
                  coord: [p.t, v],
                  symbolSize:
                    4 + 14 * Math.sqrt((p.tried - p.answered) / p.tried),
                },
              ];
        }),
  });
  return { markPointOf, key: any ? [lostKey(keyName)] : [], top };
}

// a line's [time, value] pairs, broken (a null) where intervals are missing - WTF not running, say
export function lineData(
  s: ISeries,
  value: (p: IPoint) => number | undefined
): [number, number | null][] {
  const result: [number, number | null][] = [];
  let previous: IPoint | undefined;
  for (const p of s.points) {
    const step = (previous?.intervalSeconds ?? 0) * 1000;
    if (previous !== undefined && p.t - previous.t > 1.5 * step) {
      result.push([previous.t + step, null]);
    }
    result.push([p.t, value(p) ?? null]);
    previous = p;
  }
  return result;
}

// markers only while a line has too few points to be drawn: one between gaps draws nothing
export function showSymbol(s: ISeries): boolean {
  return s.points.length <= 3;
}

// A value of kind, in the unit it is charted and shown in
export function chartValue(kind: MeasurementKind, v: number): number {
  switch (kind) {
    case 'WiFi-Receive-Rate':
    case 'WiFi-Transmit-Rate':
      return v / 1e6; // bit/s -> Mbit/s
    case 'Bytes-Received':
    case 'Bytes-Sent':
      return (v * 8) / 1e6; // bytes/s -> Mbit/s
    default:
      return v;
  }
}
export function formatValue(
  kind: MeasurementKind,
  v: number | undefined
): string {
  if (v === undefined) {
    return '-';
  }
  const c = chartValue(kind, v);
  switch (kind) {
    case 'Gateway':
    case 'Gateway-By-Link':
    case 'Device':
    case 'ISP':
    case 'Internet':
    case 'DNS':
    case 'DNS-Popular':
      return `${c.toFixed(1)} ms`;
    case 'WiFi-Signal-Quality':
      return `${c.toFixed(0)}%`;
    case 'WiFi-Receive-Rate':
    case 'WiFi-Transmit-Rate':
      return `${c.toFixed(0)} Mbit/s`;
    case 'Bytes-Received':
    case 'Bytes-Sent':
      return `${c < 10 ? c.toFixed(2) : c.toFixed(0)} Mbit/s`;
    default:
      return `${c < 10 ? c.toFixed(2) : c.toFixed(0)}/s`;
  }
}
export const kKindNames: Record<MeasurementKind, string> = {
  Gateway: 'Round-trip time',
  'Gateway-By-Link': 'Round-trip time',
  Device: 'Round-trip time',
  ISP: 'Round-trip time',
  Internet: 'Round-trip time',
  DNS: 'DNS lookup time',
  'DNS-Popular': 'DNS lookup time',
  'WiFi-Signal-Quality': 'Wi-Fi signal quality',
  'WiFi-Receive-Rate': 'Wi-Fi receive rate',
  'WiFi-Transmit-Rate': 'Wi-Fi transmit rate',
  'Bytes-Received': 'Received',
  'Bytes-Sent': 'Sent',
  Errors: 'Errors',
  'Packets-Dropped': 'Packets dropped',
  'TCP-Retransmits': 'TCP retransmits',
};

// What a series is called in a compact line: its name, and for one of several read from an interface, which
const kShortNames_: Partial<Record<MeasurementKind, string>> = {
  'WiFi-Receive-Rate': 'receive',
  'WiFi-Transmit-Rate': 'transmit',
  'Bytes-Received': 'in',
  'Bytes-Sent': 'out',
  Errors: 'errors',
  'Packets-Dropped': 'drops',
  'TCP-Retransmits': 'TCP retransmits',
};
export function shortName(
  s: Pick<ISeries, 'kind' | 'name' | 'compactName'>
): string {
  const name = s.compactName ?? s.name;
  const k = kShortNames_[s.kind];
  return k === undefined ? name : `${name} ${k}`;
}

// The charts' plot area, inside the canvas
export interface IGrid {
  left: number;
  right: number;
  top: number;
  bottom: number;
}
export const kGrid: IGrid = { left: 64, right: 24, top: 40, bottom: 28 };

function escapeHTML_(s: string): string {
  return s.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');
}

// The hover readout, compact: a line per series - its color, its value, its name - under the time and hint
export function readoutHTML(
  t: number,
  hint: string | undefined,
  lines: { color: string; value: string; name: string }[]
): string {
  const time = DateTime.fromMillis(t).toLocaleString(DateTime.TIME_SIMPLE);
  const result = [
    `<div style="color: #757575; font-size: 11px">${time}${
      hint === undefined ? '' : ` - ${hint}`
    }</div>`,
  ];
  for (const l of lines) {
    // a line key, as the lines are drawn
    const key = `<span style="display: inline-block; width: 12px; height: 2px; margin: 0 6px 3px 0; background: ${l.color}"></span>`;
    result.push(
      `<div>${key}<b>${escapeHTML_(l.value)}</b> ${escapeHTML_(l.name)}</div>`
    );
  }
  return result.join('');
}

// in the plot's top corner away from the pointer - not following it, so it covers nothing being pointed at
function readoutPosition_(
  point: number[],
  size: { contentSize: number[]; viewSize: number[] },
  grid: IGrid
): number[] {
  const y = grid.top + 4;
  return point[0] > size.viewSize[0] / 2
    ? [grid.left + 8, y]
    : [size.viewSize[0] - size.contentSize[0] - grid.right - 8, y];
}

// ECharts' tooltip option for the readout, with its formatter; grid: the plot area
export function readoutTooltip(
  formatter: (params: unknown) => string,
  grid = kGrid
) {
  return {
    trigger: 'axis',
    formatter,
    position: (
      point: number[],
      _params: unknown,
      _dom: unknown,
      _rect: unknown,
      size: { contentSize: number[]; viewSize: number[] }
    ) => readoutPosition_(point, size, grid),
    transitionDuration: 0,
    backgroundColor: 'rgba(255, 255, 255, 0.9)',
    borderColor: '#e0e0e0',
    borderWidth: 1,
    padding: [4, 8],
    textStyle: { fontSize: 12, color: '#424242' },
    extraCssText: 'box-shadow: none; line-height: 1.5;',
  };
}

// What ECharts gives the readout's formatter: one per line at the time pointed at
export interface IReadoutParam {
  seriesId: string;
  color: string;
  value: [number, number | null];
}
