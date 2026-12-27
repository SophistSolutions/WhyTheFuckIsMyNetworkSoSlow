/**
 *  A network's parts, with its devices: which layer each watched device is in, the words for how each part is doing, and the
 *  last 24 hours of each layer - for the home page and the Measurements page, so that both say the same.
 */
import { ShallowRef, shallowReactive, shallowRef } from 'vue';

import { IDevice } from 'src/models/device/IDevice';
import {
  HealthStatus,
  IMeasurementRecent,
  INetworkHealth,
  INetworkPastHealth,
  IProbedHealth,
} from 'src/models/IMeasurements';
import { fetchNetworkPastHealth } from 'src/proxy/API';
import {
  HopKind,
  IJudged,
  ILayer,
  IOwnLink,
  IPastBlock,
  ITimes,
  LayerKind,
  accessPoints,
  inTrouble,
  layerFromPings,
  layersOf,
  ownLink,
  pastBlocks,
  statusColor,
  statusesOf,
  troublesOf,
} from 'src/utils/Health';
import { kPublicHostOperators } from 'src/utils/PublicHosts';

// How something is doing, e.g. "Normal", "Very slow and losing pings"
export function statusText({ status, troubles }: IJudged): string {
  const words = troubles.map((t) =>
    t.status === 'Bad'
      ? t.what.replace(/^slow/, 'very slow').replace(/^losing/, 'losing many')
      : t.what
  );
  return words.length > 0
    ? words.join(' and ').replace(/^./, (c) => c.toUpperCase())
    : status === 'None'
    ? 'Not measured'
    : 'Normal';
}
export const kHopNames: Record<HopKind, string> = {
  Gateway: 'Your router',
  ISP: 'Your ISP',
  Internet: 'The internet',
  DNS: 'DNS',
};

// The two layers: the base is the wired network and the way out, which the Wi-Fi rests on
export type LayerName = 'base' | 'wifi';
export const kLayerNames: Record<LayerName, string> = {
  base: 'Wired network and internet',
  wifi: 'Wi-Fi',
};

export function hostName(h: IProbedHealth): string {
  const target = h.targets?.[0] ?? '';
  return kPublicHostOperators[target] ?? target;
}
export function healthText(h?: IProbedHealth): string {
  if (h === undefined || h.status === 'None') {
    return 'not measured';
  }
  if (h.roundTrip === undefined) {
    return 'no answer';
  }
  const lost =
    h.lossPercent !== undefined && h.lossPercent > 0
      ? `, ${h.lossPercent.toFixed(0)}% lost`
      : '';
  return `${h.roundTrip.toFixed(1)} ms${lost}`;
}
export function usualText(h?: IProbedHealth): string {
  return h?.usual !== undefined
    ? `usual ${h.usual.toFixed(1)}`
    : h?.soFar !== undefined
    ? `so far ${h.soFar.toFixed(1)}`
    : '';
}
// what it was judged by
export function limitsTitle(h?: IProbedHealth): string | undefined {
  if (h === undefined) {
    return undefined;
  }
  const ms = (x: number) => `${x.toFixed(1)} ms`;
  const slow =
    h.usual !== undefined
      ? `Slow above ${ms(h.slowAbove)}: its usual is ${ms(
          h.usual
        )}, in its best hours of the last two weeks`
      : h.soFar !== undefined
      ? `Slow above ${ms(h.slowAbove)}: it has been ${ms(
          h.soFar
        )} so far, and to know its usual takes a day`
      : 'Too early to call it slow: that takes an hour of measurements';
  const probes = h.kind === 'DNS' ? 'lookups' : 'pings';
  return [
    slow,
    `Very slow above ${ms(h.badAbove)}, whatever is usual`,
    `Losing ${probes}: 10% of them or more - losing many: 30%`,
  ].join('\n');
}
// how it was doing, and its usual
export function troubleText(name: string, h: IProbedHealth): string {
  return [`${name}: ${healthText(h)}`, usualText(h)]
    .filter((x) => x)
    .join(', ');
}
export function textColor(s?: HealthStatus): string {
  return s === 'Normal' || s === 'None' || s === undefined
    ? ''
    : `text-${statusColor(s)}`;
}

export interface INetworkParts {
  own: IOwnLink;
  waiting: boolean; // for the devices: until each is known, none is put in a layer
  deviceAt: (address: string) => IDevice | undefined;
  knownLayer: (address: string) => LayerKind | undefined; // not a guess from ping times: none, if that is all there is
  pingsSay: (address: string) => LayerKind | undefined; // the guess from a device's own pings: none if not clear
  layers?: Record<LayerKind, ILayer>; // none without health
}

// f, but computed only once for each address
function once_<T>(f: (address: string) => T): (address: string) => T {
  const known = new Map<string, T>();
  return (address) => {
    if (!known.has(address)) {
      known.set(address, f(address));
    }
    return known.get(address) as T;
  };
}

// devicesLoading: more devices are on their way
export function networkParts(
  health: INetworkHealth | undefined,
  recent: IMeasurementRecent[],
  devices: IDevice[],
  devicesLoading: boolean
): INetworkParts {
  const own = ownLink(recent, health);
  // Each quarter of an hour of the past asks all of this of every device watched: so each answer is found once, and kept
  const byAddress = new Map<string, IDevice>();
  for (const d of devices) {
    for (const a of Object.values(d.attachedNetworks ?? {})) {
      for (const address of a.localAddresses ?? []) {
        if (!byAddress.has(address)) {
          byAddress.set(address, d);
        }
      }
    }
  }
  const deviceAt = (address: string) => byAddress.get(address);
  // Not every watched device is known yet: each may be in any layer, so none is judged from the others alone
  const waiting =
    devicesLoading &&
    (health?.watchedDevices ?? []).some(
      (h) => deviceAt(h.targets?.[0] ?? '') === undefined
    );
  const accessPointIDs = accessPoints(devices, recent);
  const knownLayer = once_((address: string): LayerKind | undefined => {
    const device = deviceAt(address);
    if (waiting) {
      return 'NotKnown';
    }
    if (device && accessPointIDs.has(device.id)) {
      return 'AccessPoints';
    }
    switch (device?.userOverrides?.connection) {
      case 'Wired':
        return 'Wired';
      case 'Wi-Fi':
        return 'WiFi';
    }
    return undefined; // 'Both' too: each of its addresses is guessed
  });
  const pingsSay = once_((address: string) =>
    layerFromPings(deviceAt(address), address)
  );
  return {
    own,
    waiting,
    deviceAt,
    knownLayer,
    pingsSay,
    layers:
      health &&
      layersOf(
        health,
        own,
        (h) => knownLayer(h.targets?.[0] ?? ''),
        (h) => pingsSay(h.targets?.[0] ?? '')
      ),
  };
}

// A device's name, short enough for a list: without the local domain, or the ID a Sonos ends its name with
function shortName_(name: string): string {
  return name.replace(/ - RINCON_\w+$/, '').replace(/\.(lan|local|home)$/, '');
}

// A watched device as shown
export interface IDeviceItem {
  target: string; // the address probed
  fullName: string;
  name: string; // short, with the address's end where several have one name
  link?: string;
}
// The devices at targets, by name
export function deviceItems(
  targets: string[],
  parts: INetworkParts
): IDeviceItem[] {
  const named = targets.map((target) => {
    const device = parts.deviceAt(target);
    return {
      target,
      fullName: device?.name ?? target,
      name: device ? shortName_(device.name) : target,
      link: device ? `/#/device/${device.id}` : undefined,
    };
  });
  return named
    .map((d) => ({
      ...d,
      name:
        named.filter((x) => x.name === d.name).length > 1
          ? `${d.name} ${d.target.replace(/^.*(?=[.:])/, '')}`
          : d.name,
    }))
    .sort((a, b) => a.name.localeCompare(b.name));
}

// What was wrong with the devices of a layer, a line each
function devicesTrouble_(layer: ILayer, parts: INetworkParts): string[] {
  const byTarget = new Map(layer.devices.map((h) => [h.targets?.[0] ?? '', h]));
  return deviceItems([...byTarget.keys()], parts).flatMap((d) => {
    const h = byTarget.get(d.target);
    return h && inTrouble(h.status) ? [troubleText(d.name, h)] : [];
  });
}

/*
 *  The last 24 hours of a layer (or the times of span), judged as it is now - with the devices where they are now, and this
 *  machine linked as it is now: what is stored does not say. now: the health now (parts' own). since: as pastBlocks.
 */
export function layerBlocks(
  layer: LayerName,
  past: INetworkPastHealth[],
  now: INetworkHealth,
  parts: INetworkParts,
  span?: ITimes,
  since?: number
): IPastBlock[] {
  const judge = (h: INetworkHealth) => {
    const ofThen = layersOf(
      h,
      parts.own,
      (d) => parts.knownLayer(d.targets?.[0] ?? ''),
      (d) => parts.pingsSay(d.targets?.[0] ?? '')
    );
    const { status, troubles } = statusesOf(h, ofThen, parts.own)[layer];
    if (layer === 'base' && status === 'None' && h.status !== 'None') {
      return {
        status,
        troubles,
        text: 'not known, as the Wi-Fi it is seen through was in trouble',
      };
    }
    // on Wi-Fi alone, the way to the router is the Wi-Fi's
    const hops = h.hops.filter(
      (x) =>
        inTrouble(x.status) &&
        (x.kind === 'Gateway' && !parts.own.wired ? 'wifi' : 'base') === layer
    );
    const lines =
      status === 'None'
        ? []
        : [
            ...hops.map((x) => troubleText(kHopNames[x.kind as HopKind], x)),
            ...(layer === 'base'
              ? devicesTrouble_(ofThen.Wired, parts)
              : [
                  ...devicesTrouble_(ofThen.AccessPoints, parts),
                  ...devicesTrouble_(ofThen.WiFi, parts),
                ]),
          ];
    // one slow device is not the layer's trouble (judgeLayer_), but its line in a chart may well stand out
    const but = !inTrouble(status) && lines.length > 0 ? ', but for:' : '';
    const text = statusText({ status, troubles }).toLowerCase() + but;
    return { status, troubles, text: [text, ...lines].join('\n') };
  };
  return pastBlocks(past, now, judge, span, since);
}

// The same of one thing probed: find finds it in a health
export function probedBlocks(
  past: INetworkPastHealth[],
  now: INetworkHealth,
  find: (h: INetworkHealth) => IProbedHealth | undefined,
  span?: ITimes,
  since?: number
): IPastBlock[] {
  const judge = (h: INetworkHealth) => {
    const p = find(h);
    const judged = { status: p?.status ?? 'None', troubles: troublesOf(p) };
    const text = statusText(judged).toLowerCase();
    return {
      ...judged,
      text: p && p.status !== 'None' ? troubleText(text, p) : text,
    };
  };
  return pastBlocks(past, now, judge, span, since);
}

/*
 *  How a network was doing on days past, by day (UTC, YYYY-MM-DD). A day over is read once; today, no more often than every
 *  5 minutes, as intervals are stored - and there are none yet while WTF, just started, gathers what to judge them by.
 */
export function pastDaysOf(networkID: string): {
  days: Map<string, INetworkPastHealth[]>; // reactive: those read so far
  load: (days: string[]) => Promise<void>;
} {
  const kRefreshMS = 5 * 60 * 1000;
  const days = shallowReactive(new Map<string, INetworkPastHealth[]>());
  const loadedAt = new Map<string, number>(); // ms since the epoch
  const loading = new Set<string>();
  const isOver = (day: string) =>
    (loadedAt.get(day) ?? 0) > Date.parse(day) + 24 * 60 * 60 * 1000 + 60_000; // its last interval stored
  const load = async (wanted: string[]) => {
    await Promise.all(
      wanted
        .filter(
          (d) =>
            !loading.has(d) &&
            (!days.get(d)?.length ||
              (!isOver(d) && Date.now() - (loadedAt.get(d) ?? 0) > kRefreshMS))
        )
        .map(async (d) => {
          loading.add(d);
          try {
            days.set(d, await fetchNetworkPastHealth(networkID, d));
            loadedAt.set(d, Date.now());
          } catch {
            // logged; what was read before is still true, and it is tried again
          } finally {
            loading.delete(d);
          }
        })
    );
  };
  return { days, load };
}

/*
 *  A network's last 24 hours. They change as intervals are stored, every 5 minutes, so refresh, however often it is called,
 *  reads them no more often - but there are none yet while WTF, just started, gathers them.
 */
export function pastHealthOf(networkID: string): {
  past: ShallowRef<INetworkPastHealth[] | undefined>;
  refresh: () => Promise<void>;
} {
  const kRefreshSeconds = 5 * 60;
  const past = shallowRef<INetworkPastHealth[]>();
  let loadedAt = 0; // ms since the epoch
  let loading = false;
  const refresh = async () => {
    const old = Date.now() - loadedAt > kRefreshSeconds * 1000;
    if (loading || !(old || past.value?.length === 0)) {
      return;
    }
    loading = true;
    try {
      past.value = await fetchNetworkPastHealth(networkID);
      loadedAt = Date.now();
    } catch {
      // logged; what was loaded before is still true, and it is tried again
    } finally {
      loading = false;
    }
  };
  return { past, refresh };
}
