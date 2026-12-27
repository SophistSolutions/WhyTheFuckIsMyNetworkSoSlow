/**
 *  What WTF probes, for the Measurements page's Round-trip tab: in the two layers the home page shows, one of which is
 *  charted at a time - each thing in it with a line, and with how it was doing, in blocks, on the day shown.
 */
import { DateTime } from 'luxon';
import { computed, reactive, ref, shallowReactive, watch } from 'vue';

import { IDevice } from 'src/models/device/IDevice';
import {
  HealthStatus,
  IMeasurementRecent,
  INetworkHealth,
  INetworkPastHealth,
  IProbedHealth,
  MeasurementKind,
} from 'src/models/IMeasurements';
import { INetwork } from 'src/models/network/INetwork';
import { GetNetworkName, SortNetworks } from 'src/models/network/Utils';
import { fetchNetworkHealth, fetchRecentMeasurements } from 'src/proxy/API';
import {
  HopKind,
  IPastBlock,
  ITimes,
  LayerKind,
  measuringSince,
} from 'src/utils/Health';
import {
  IPoint,
  ISeries,
  color,
  kProbedKinds,
  utcDaysOf,
} from 'src/utils/Measurements';
import {
  INetworkParts,
  LayerName,
  deviceItems,
  healthText,
  kHopNames,
  kLayerNames,
  layerBlocks,
  limitsTitle,
  networkParts,
  pastDaysOf,
  probedBlocks,
  statusText,
} from 'src/utils/NetworkParts';
import { kPublicHostOperators } from 'src/utils/PublicHosts';

// One thing probed
export interface IProbedRow {
  key: string; // the same from one load, and one day, to the next
  name: string; // {host} in it is the machine WTF runs on (HostText)
  title: string; // the name in full, and what is probed
  series: ISeries[]; // its lines: several if the network's addresses changed in the day
  blocksOf: (day: DateTime) => IPastBlock[] | undefined; // how it was doing: none if not judged, or not known yet
  healthOf: (h: INetworkHealth) => IProbedHealth | undefined;
  now?: IProbedHealth;
  parts: IProbedRow[]; // what it is made of, if that has rows of its own
}
// Rows judged together
export interface IProbedGroup {
  key: string;
  network?: INetwork; // that they are on, if WTF knows it
  layer?: LayerName; // none: devices WTF cannot put in one
  name: string;
  rows: IProbedRow[];
  blocksOf: (day: DateTime) => IPastBlock[] | undefined; // how they were doing, together: none if not judged, or not known yet
}
// A network's series, and what is read of it to judge them
interface INetwork_ {
  key: string;
  network?: INetwork;
  all: ISeries[];
}

// One as shown: in the chart, and as a row
export interface IShownRow extends IProbedRow {
  depth: number; // 1: a part of the one before
  color: string;
  dash: 'solid' | 'dashed' | 'dotted';
  blocks?: IPastBlock[]; // of the day shown
}
const kDashes_ = ['dashed', 'dotted'] as const;

// How something was doing at a time (or now), in words
export interface IProbedValue {
  text: string;
  status?: HealthStatus;
  title?: string;
}

function median_(values: (number | undefined)[]): number | undefined {
  const sorted = values
    .filter((v): v is number => v !== undefined)
    .sort((a, b) => a - b);
  const m = Math.floor(sorted.length / 2);
  return sorted.length === 0
    ? undefined
    : sorted.length % 2 === 1
    ? sorted[m]
    : (sorted[m - 1] + sorted[m]) / 2;
}

/*
 *  The public hosts as one line: of each figure, the middle one of theirs, so no one of them far away or in trouble makes
 *  it. One that never answered all day (blocked here, say) counts for nothing - unless none answered.
 */
function theInternet_(id: string, hosts: ISeries[]): ISeries {
  const answering = hosts.filter((s) => s.points.some((p) => p.answered > 0));
  const byTime = new Map<number, IPoint[]>();
  for (const s of answering.length > 0 ? answering : hosts) {
    for (const p of s.points) {
      byTime.set(p.t, [...(byTime.get(p.t) ?? []), p]);
    }
  }
  const middle = (
    ps: IPoint[],
    what: 'min' | 'average' | 'max' | 'p95' | 'jitter'
  ) => median_(ps.map((p) => p[what]));
  return {
    ...hosts[0],
    id,
    detail: `the middle one of ${hosts.length} public hosts`,
    points: [...byTime.entries()]
      .sort(([a], [b]) => a - b)
      .map(([t, ps]) => ({
        t,
        intervalSeconds: ps[0].intervalSeconds,
        tried: ps.reduce((sum, p) => sum + p.tried, 0),
        answered: ps.reduce((sum, p) => sum + p.answered, 0),
        min: middle(ps, 'min'),
        average: middle(ps, 'average'),
        max: middle(ps, 'max'),
        p95: middle(ps, 'p95'),
        jitter: middle(ps, 'jitter'),
      })),
  };
}

// What is read of a network, to say how its rows are doing
interface INetworkState_ {
  health?: INetworkHealth;
  recent: IMeasurementRecent[];
  answered: boolean; // both were asked for, and came, or failed
}

const kBlockMS_ = 15 * 60 * 1000;

// DNS too: it is one of the steps on the way out, and as slow a one as any
const kKinds_: MeasurementKind[] = [...kProbedKinds, 'DNS'];

/*
 *  series: the day's, of every kind. networks, devices: those known, undefined until they are. onlyNetwork: the ID of
 *  the only network whose series they are, if so. alone: they are one device's, so a row stands for itself, in no layer.
 *  layer: the one charted at first. otherDays: those to know the blocks of too.
 */
export function useProbedRows(of: {
  series: () => ISeries[];
  day: () => DateTime;
  networks: () => INetwork[] | undefined;
  devices: () => IDevice[] | undefined;
  onlyNetwork: () => string | undefined;
  alone: () => boolean;
  layer: LayerName | undefined;
  otherDays: () => DateTime[];
}) {
  // The networks of the series, those seen last first - each with its series. Several can have the same addresses
  // (192.168.1.0/24, at home and at work): the gateway's hardware address tells which.
  const seriesByNetwork = computed((): INetwork_[] => {
    const sorted: INetwork[] = SortNetworks(of.networks() ?? []);
    const result = new Map<string, { network?: INetwork; all: ISeries[] }>();
    for (const s of of.series().filter((s) => kKinds_.includes(s.kind))) {
      const addresses = s.stored.networkAddresses ?? [];
      const gateways = s.stored.gatewayHardwareAddresses ?? [];
      const here = sorted.filter((n) =>
        n.networkAddresses.some((a) => addresses.includes(a))
      );
      const network =
        sorted.find((n) => n.id === of.onlyNetwork()) ??
        here.find((n) =>
          (n.gatewayHardwareAddresses ?? []).some((a) => gateways.includes(a))
        ) ??
        here[0];
      const key = network?.id ?? addresses.join(', ');
      const x = result.get(key) ?? { network, all: [] };
      x.all.push(s);
      result.set(key, x);
    }
    const order = (key: string) => {
      const i = sorted.findIndex((n) => n.id === key);
      return i < 0 ? sorted.length : i;
    };
    return [...result.entries()]
      .map(([key, x]) => ({ key, ...x }))
      .sort((a, b) => order(a.key) - order(b.key));
  });

  const states = shallowReactive(new Map<string, INetworkState_>());
  const pastOf = new Map<string, ReturnType<typeof pastDaysOf>>();
  const pastOf_ = (id: string) => {
    const past = pastOf.get(id) ?? pastDaysOf(id);
    pastOf.set(id, past);
    return past;
  };
  function loadPast_() {
    const wanted = [
      ...new Set(
        [of.day(), ...of.otherDays()].flatMap((d) =>
          utcDaysOf(d, d.plus({ days: 1 }))
        )
      ),
    ];
    const today = DateTime.utc().toISODate() ?? '';
    for (const { network } of seriesByNetwork.value) {
      if (network !== undefined) {
        void pastOf_(network.id).load(wanted.filter((d) => d <= today));
      }
    }
  }
  async function loadNetwork_(id: string) {
    const change = (x: Partial<INetworkState_>) =>
      states.set(id, {
        recent: [],
        answered: false,
        ...states.get(id),
        ...x,
      });
    const [h, r] = await Promise.allSettled([
      fetchNetworkHealth(id),
      fetchRecentMeasurements({ network: id }),
    ]);
    // one that failed is logged: what was read before stays
    change({
      answered: true,
      ...(h.status === 'fulfilled' ? { health: h.value } : {}),
      ...(r.status === 'fulfilled' ? { recent: r.value } : {}),
    });
  }
  function refresh() {
    for (const { network } of seriesByNetwork.value) {
      if (network !== undefined) {
        void loadNetwork_(network.id);
      }
    }
    loadPast_();
  }
  watch(
    () =>
      seriesByNetwork.value.flatMap(({ network }) =>
        network === undefined ? [] : [network.id]
      ),
    (ids) =>
      ids
        .filter((id) => !states.has(id))
        .forEach((id) => {
          states.set(id, { recent: [], answered: false });
          void loadNetwork_(id);
        }),
    { immediate: true }
  );
  watch(
    () =>
      [
        of.day().toMillis(),
        ...of.otherDays().map((d) => d.toMillis()),
        ...seriesByNetwork.value.map(({ key }) => key),
      ].join(),
    loadPast_,
    { immediate: true }
  );

  // Until all that says which layer a device is in has come, there are no rows: else they would move from one to another
  const ready = computed(
    () =>
      of.networks() !== undefined &&
      of.devices() !== undefined &&
      seriesByNetwork.value.every(
        ({ network }) =>
          network === undefined || states.get(network.id)?.answered
      )
  );

  function groupsOf_({ key, network, all }: INetwork_): IProbedGroup[] {
    const state = network && states.get(network.id);
    const parts = networkParts(
      state?.health,
      state?.recent ?? [],
      of.devices() ?? [],
      false
    );
    const now = state?.health;
    // that day's blocks, of what judge makes of what is known of it
    const blocksOf = (
      day: DateTime,
      judge: (
        past: INetworkPastHealth[],
        now: INetworkHealth,
        span: ITimes
      ) => IPastBlock[]
    ): IPastBlock[] | undefined => {
      if (!network || !now) {
        return undefined;
      }
      const end = day.plus({ days: 1 });
      const { days } = pastOf_(network.id);
      const wanted = utcDaysOf(day, end);
      const past = wanted.flatMap((d) => days.get(d) ?? []);
      // With nothing in it, it was not measured - or not read yet, or WTF, just started, has no day to tell of
      const known =
        past.length > 0 ||
        (wanted.every((d) => days.has(d)) &&
          [...days.values()].some((x) => x.length > 0));
      return known
        ? judge(past, now, { from: day.toMillis(), to: end.toMillis() })
        : undefined;
    };

    const row = (
      id: string,
      x: Pick<IProbedRow, 'name' | 'title' | 'series'> &
        Partial<Pick<IProbedRow, 'healthOf' | 'parts'>>
    ): IProbedRow => {
      const healthOf = x.healthOf ?? (() => undefined);
      return {
        key: `${key}|${id}`,
        parts: [],
        ...x,
        healthOf,
        now: now && healthOf(now),
        blocksOf: (day) =>
          x.healthOf &&
          blocksOf(day, (past, now, span) =>
            probedBlocks(past, now, healthOf, span, measuringSince(network))
          ),
      };
    };
    const hopOf = (kind: HopKind) => (h: INetworkHealth) =>
      h.hops.find((x) => x.kind === kind);
    // a hop's row, of its series: none on a day without any
    const hopRow = (kind: HopKind, name = kHopNames[kind]): IProbedRow[] => {
      const series = all.filter((s) => s.kind === kind);
      return series.length === 0
        ? []
        : [
            row(kind, {
              name,
              title:
                kind === 'DNS'
                  ? 'How long it takes to look up a name no cache knows - as on opening a site for the first time'
                  : `${kHopNames[kind]}: ${targets_(series).join(', ')}`,
              series,
              healthOf: hopOf(kind),
            }),
          ];
    };
    const internetRow = (): IProbedRow[] => {
      const hosts = targets_(all.filter((s) => s.kind === 'Internet')).map(
        (target) =>
          row(`Internet|${target}`, {
            name: kPublicHostOperators[target] ?? target,
            title: `A public host: ${target}`,
            series: all.filter(
              (s) => s.kind === 'Internet' && s.stored.target === target
            ),
            healthOf: (h) =>
              h.publicHosts?.find((x) => x.targets?.includes(target)),
          })
      );
      return hosts.length === 0
        ? []
        : [
            row('Internet', {
              name: kHopNames.Internet,
              title: `The middle one of the public hosts: ${hosts
                .map((h) => h.name)
                .join(', ')}`,
              series: [
                theInternet_(
                  `i${key}`.replace(/-/g, ''),
                  hosts.flatMap((h) => h.series)
                ),
              ],
              healthOf: hopOf('Internet'),
              parts: hosts.length > 1 ? hosts : [],
            }),
          ];
    };
    const deviceTargets = targets_(all.filter((s) => s.kind === 'Device'));
    const deviceRows = (kind: LayerKind): IProbedRow[] =>
      deviceItems(
        deviceTargets.filter((t) => layerOf_(t, parts) === kind),
        parts
      ).map((d) =>
        row(`Device|${d.target}`, {
          name: d.name,
          title: `${d.fullName} (${d.target})`,
          series: all.filter(
            (s) => s.kind === 'Device' && s.stored.target === d.target
          ),
          healthOf: (h) =>
            h.watchedDevices?.find((x) => x.targets?.includes(d.target)),
        })
      );

    // The way to the router over this machine's own Wi-Fi: timed apart where it is wired too, else the only way there is
    const wifiInterfaces = new Set(
      of
        .series()
        .filter((s) => s.kind === 'WiFi-Signal-Quality')
        .flatMap((s) => s.stored.interfaces ?? [])
    );
    const overWiFi = all.filter(
      (s) =>
        s.kind === 'Gateway-By-Link' &&
        (s.stored.interfaces ?? []).some((i) => wifiInterfaces.has(i))
    );
    const onWiFiAlone =
      !parts.own.wired &&
      (parts.own.wifi !== undefined ||
        all.some(
          (s) =>
            s.kind === 'Gateway' &&
            (s.stored.interfaces ?? []).every((i) => wifiInterfaces.has(i))
        ));
    const ownWiFiRow = (): IProbedRow[] =>
      onWiFiAlone
        ? hopRow('Gateway', "{host}'s Wi-Fi")
        : overWiFi.length === 0
        ? []
        : [
            row('OwnWiFi', {
              name: "{host}'s Wi-Fi",
              title: 'Your router, over that Wi-Fi: not judged yet',
              series: overWiFi,
            }),
          ];

    const blocksOfLayer = (layer: LayerName) => (day: DateTime) =>
      blocksOf(day, (past, now, span) =>
        layerBlocks(layer, past, now, parts, span, measuringSince(network))
      );
    const groups: IProbedGroup[] = [
      {
        key: `${key}|base`,
        layer: 'base',
        name: kLayerNames.base,
        blocksOf: blocksOfLayer('base'),
        rows: [
          ...internetRow(),
          ...hopRow('DNS'),
          ...hopRow('ISP'),
          ...(onWiFiAlone ? [] : hopRow('Gateway')),
          ...deviceRows('Wired'),
        ],
      },
      {
        key: `${key}|wifi`,
        layer: 'wifi',
        name: kLayerNames.wifi,
        blocksOf: blocksOfLayer('wifi'),
        rows: [
          ...deviceRows('AccessPoints'),
          ...ownWiFiRow(),
          ...deviceRows('WiFi'),
        ],
      },
      {
        key: `${key}|other`,
        name: 'Not known',
        blocksOf: () => undefined,
        rows: deviceRows('NotKnown'),
      },
    ];
    if (of.alone()) {
      const rows = groups.flatMap((g) => g.rows);
      return [
        {
          key: `${key}|alone`,
          network,
          name: 'It',
          blocksOf: rows.length === 1 ? rows[0].blocksOf : () => undefined,
          rows,
        },
      ];
    }
    const several = seriesByNetwork.value.length > 1;
    return groups
      .filter((g) => g.rows.length > 0)
      .map((g) => ({
        ...g,
        network,
        name: several
          ? `${network ? GetNetworkName(network) : key}: ${g.name}`
          : g.name,
      }));
  }

  // The things that can be charted: one group at a time
  const groups = computed((): IProbedGroup[] =>
    ready.value ? seriesByNetwork.value.flatMap(groupsOf_) : []
  );
  const chosenKey = ref<string>();
  const group = computed((): IProbedGroup | undefined => {
    const chosen = groups.value.find((g) => g.key === chosenKey.value);
    if (chosen !== undefined || groups.value.length === 0) {
      return chosen;
    }
    // the network of the one chosen before may not be there on this day
    const layer = chosenKey.value?.replace(/^.*\|/, '') ?? of.layer;
    return (
      groups.value.find((g) => g.key.endsWith(`|${layer}`)) ?? groups.value[0]
    );
  });

  // Its rows, and the parts of those opened. A part is drawn as its row is, only dashed.
  const opened = reactive(new Set<string>());
  const rows = computed((): IShownRow[] =>
    (group.value?.rows ?? []).flatMap((r, i) => [
      {
        ...r,
        blocks: r.blocksOf(of.day()),
        depth: 0,
        color: color(i),
        dash: 'solid' as const,
      },
      ...(opened.has(r.key)
        ? r.parts.map((p, n) => ({
            ...p,
            blocks: p.blocksOf(of.day()),
            depth: 1,
            color: color(i),
            dash: kDashes_[n % kDashes_.length],
          }))
        : []),
    ])
  );
  function open(row: IProbedRow) {
    if (!opened.delete(row.key)) {
      opened.add(row.key);
    }
  }
  const lines = computed(() =>
    rows.value.flatMap((r) =>
      r.series.map((s) => ({
        ...s,
        rowKey: r.key,
        name: r.name,
        color: r.color,
        dash: r.dash,
      }))
    )
  );

  // How a row was doing in the quarter of an hour of at; without at, now - or on an earlier day, the day's middle one
  function valueOf(
    row: IShownRow,
    at: number | undefined,
    isToday: boolean
  ): IProbedValue {
    const start =
      at === undefined ? undefined : Math.floor(at / kBlockMS_) * kBlockMS_;
    const block = row.blocks?.find((b) => b.start === start);
    const health =
      start === undefined
        ? isToday
          ? row.now
          : undefined
        : block?.health && row.healthOf(block.health);
    if (health !== undefined && health.status !== 'None') {
      return {
        text: healthText(health),
        status: health.status,
        title: limitsTitle(health),
      };
    }
    // not judged: from what is stored
    const points = row.series.flatMap((s) => s.points);
    const last = Math.max(...points.map((p) => p.t));
    const then = points.filter((p) =>
      start !== undefined
        ? p.t >= start && p.t < start + kBlockMS_
        : isToday
        ? p.t === last && p.t > Date.now() - kBlockMS_
        : true
    );
    const v = median_(then.map((p) => p.average));
    return {
      text:
        v !== undefined
          ? `${v.toFixed(1)} ms`
          : then.some((p) => p.tried > 0)
          ? 'no answer'
          : 'not measured',
    };
  }
  // the same of the group, from its blocks of the day shown
  function groupValueOf(
    blocks: IPastBlock[] | undefined,
    at: number | undefined,
    isToday: boolean
  ): IProbedValue | undefined {
    const block =
      at !== undefined
        ? blocks?.find((b) => at >= b.start && at < b.end)
        : isToday
        ? blocks?.[blocks.length - 1]
        : undefined;
    return (
      block && {
        text: statusText(block),
        status: block.status,
        title: block.text,
      }
    );
  }

  return {
    ready,
    groups,
    group,
    choose: (key: string) => (chosenKey.value = key),
    rows,
    opened,
    open,
    lines,
    refresh,
    valueOf,
    groupValueOf,
  };
}
export type ProbedRows = ReturnType<typeof useProbedRows>;

// what series probe, each once
function targets_(series: ISeries[]): string[] {
  return [...new Set(series.flatMap((s) => s.stored.target ?? []))];
}
function layerOf_(target: string, parts: INetworkParts): LayerKind {
  const layer = Object.values(parts.layers ?? {}).find((l) =>
    l.devices.some((h) => h.targets?.includes(target))
  );
  return (
    layer?.kind ??
    parts.knownLayer(target) ??
    parts.pingsSay(target) ??
    'NotKnown'
  );
}
