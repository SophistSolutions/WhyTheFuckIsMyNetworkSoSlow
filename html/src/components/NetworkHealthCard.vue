<script setup lang="ts">
/**
 *  How one network is doing now, for the home page: a verdict, then its two layers. The base is the wired network and the
 *  way out: the wired devices, the router, the ISP, the internet and DNS. The Wi-Fi rests on it, with troubles of its own,
 *  and any of the base's show through. A layer the measuring machine is on says so. The backend judges each hop and
 *  watched device against its own usual round trip (.../health); the last hour's samples (.../measurements/recent) draw
 *  the sparklines and the traffic. Refreshed.
 */
import { computed, onMounted, onUnmounted, ref } from 'vue';
import { useRouter } from 'vue-router';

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
import {
  FormatLocation,
  GetDeviceIDsInNetwork,
  GetDevicesForNetworkLink,
  GetNetworkLink,
  GetNetworkName,
} from 'src/models/network/Utils';
import { PluralizeNoun, TimeText } from 'src/utils/Linguistics';
import {
  fetchNetworkHealth,
  fetchNetworkPastHealth,
  fetchRecentMeasurements,
} from 'src/proxy/API';
import { kPublicHostOperators } from 'src/utils/PublicHosts';
import {
  HopKind,
  IBurst,
  ILayer,
  IPastBlock,
  LayerKind,
  accessPoints,
  burstsOf,
  groupByGaps,
  inTrouble,
  layerFromPings,
  layersOf,
  ownLink,
  pastBlocks,
  samplesOf,
  statusColor,
  statusesOf,
  stillLearning,
  verdict,
} from 'src/utils/Health';

import HealthStrip from 'src/components/HealthStrip.vue';
import HostText from 'src/components/HostText.vue';
import Sparkline from 'src/components/Sparkline.vue';

const props = defineProps<{
  network: INetwork;
  devices: IDevice[]; // those known: for the watched devices' names, and the count
  devicesLoading: boolean; // more are on their way
  host?: { id: string; name: string }; // the machine WTF runs on, which measures - once known
  onTop: 'Wired' | 'Wi-Fi'; // the layer shown first
  shown: string[]; // the optional parts: lastDay, usual, graphs, deviceTimes, traffic
}>();

const kRefreshSeconds_ = 15;

const health = ref<INetworkHealth>();
const recent = ref<IMeasurementRecent[]>();
const answeredAt = ref<Date>(); // when health and recent were loaded
// the last load's failure: noAnswer when WTF did not answer at all (fetch's own TypeError), not with an error status
const loadError = ref<{ noAnswer: boolean; message: string }>();

// Loads are numbered, and only the latest one's answer is shown
let lastLoad_ = 0;
let loading_ = false;
async function load() {
  const thisLoad = ++lastLoad_;
  loading_ = true;
  try {
    const [h, r] = await Promise.all([
      fetchNetworkHealth(props.network.id),
      fetchRecentMeasurements({ network: props.network.id }),
    ]);
    if (thisLoad === lastLoad_) {
      health.value = h;
      recent.value = r;
      answeredAt.value = new Date();
      loadError.value = undefined;
    }
  } catch (e) {
    if (thisLoad === lastLoad_) {
      loadError.value = {
        noAnswer: e instanceof TypeError,
        message: e instanceof Error ? e.message : String(e),
      };
    }
  } finally {
    if (thisLoad === lastLoad_) {
      loading_ = false;
    }
  }
}

// The last 24 hours change as intervals are stored, every 5 minutes - but there are none yet while WTF, just started,
// gathers them
const kPastRefreshSeconds_ = 5 * 60;
const past = ref<INetworkPastHealth[]>();
let pastLoadedAt_ = 0; // ms since the epoch
let pastLoading_ = false;
async function loadPast() {
  const old = Date.now() - pastLoadedAt_ > kPastRefreshSeconds_ * 1000;
  if (
    pastLoading_ ||
    !props.shown.includes('lastDay') ||
    !(old || past.value?.length === 0)
  ) {
    return;
  }
  pastLoading_ = true;
  try {
    past.value = await fetchNetworkPastHealth(props.network.id);
    pastLoadedAt_ = Date.now();
  } catch {
    // logged; what was loaded before is still true, and it is tried again
  } finally {
    pastLoading_ = false;
  }
}

let timer: ReturnType<typeof setInterval> | undefined;
onMounted(() => {
  void load();
  void loadPast();
  timer = setInterval(() => {
    if (!loading_) {
      void load();
    }
    void loadPast();
  }, kRefreshSeconds_ * 1000);
});
onUnmounted(() => clearInterval(timer));

// What it shows once WTF stops answering: what it said last, greyed, under when that was
const stale = computed(
  () => loadError.value !== undefined && health.value !== undefined
);
const errorText = computed((): string | undefined => {
  const e = loadError.value;
  if (e === undefined) {
    return undefined;
  }
  if (answeredAt.value === undefined) {
    return e.noAnswer
      ? 'No answer from WTF'
      : `An error from WTF: ${e.message}`;
  }
  const since = TimeText(answeredAt.value);
  return `${
    e.noAnswer
      ? `No answer from WTF since ${since}`
      : `Only errors from WTF since ${since} (${e.message})`
  } - showing what it said then`;
});

function targetsText(hop: HopKind, h?: IProbedHealth): string {
  if (hop === 'DNS') {
    return 'uncached name lookup';
  }
  if (hop === 'Internet') {
    // with how each host is doing, where that is not how the internet is
    return publicHosts.value
      .map((p) =>
        p.status === h?.status || (isSlow_(p) && isSlow_(h))
          ? hostName_(p)
          : `${hostName_(p)} (${healthText(p)})`
      )
      .join(', ');
  }
  return (h?.targets ?? []).join(', ');
}

// Those probed lately: one just taken off the settings' list no longer is
const publicHosts = computed(() =>
  (health.value?.publicHosts ?? []).filter((h) => h.status !== 'None')
);
function hostName_(h: IProbedHealth): string {
  const target = h.targets?.[0] ?? '';
  return kPublicHostOperators[target] ?? target;
}
function isSlow_(h?: IProbedHealth): boolean {
  return h?.status === 'Slow' || h?.status === 'Bad';
}
function healthText(h?: IProbedHealth): string {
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
function usualText(h?: IProbedHealth): string {
  return h?.usual !== undefined
    ? `usual ${h.usual.toFixed(1)}`
    : h?.soFar !== undefined
    ? `so far ${h.soFar.toFixed(1)}`
    : '';
}
// what it was judged by
function limitsTitle(h?: IProbedHealth): string | undefined {
  if (h === undefined) {
    return undefined;
  }
  if (h.usual === undefined && h.soFar === undefined) {
    return `Bad above ${h.badAbove.toFixed(
      1
    )} ms - too early to call it slow: that takes an hour of measurements`;
  }
  const from =
    h.usual !== undefined
      ? `from its usual, ${h.usual.toFixed(1)} ms over the last week`
      : `from what it has been so far, ${h.soFar?.toFixed(
          1
        )} ms: its usual takes a day of measurements`;
  return `Slow above ${h.slowAbove.toFixed(
    1
  )} ms, bad above ${h.badAbove.toFixed(1)} ms - ${from}`;
}
// what the internet was judged by: a line for each public host
function publicHostsTitle_(): string {
  return [
    'Each public host is judged by itself: the internet is slow only if more than half of those answering are',
    ...publicHosts.value.map((h) =>
      [`${hostName_(h)}: ${healthText(h)}`, usualText(h)]
        .filter((x) => x)
        .join(' - ')
    ),
  ].join('\n');
}
// what a hop's targets are, in full
function targetsTitle(hop: HopKind, h?: IProbedHealth): string {
  return hop === 'DNS'
    ? 'How long it takes to look up a name no cache knows - as on opening a site for the first time'
    : (h?.targets ?? []).join(', ');
}
// a burst's red dot, on hover: when, and how many of its probes went unanswered
function lostText(b: IBurst): string | null {
  if (b.lost === 0) {
    return null;
  }
  const at = new Date(b.t).toLocaleTimeString([], {
    hour: '2-digit',
    minute: '2-digit',
  });
  return `${at} - lost ${b.lost} of ${b.probes} probes`;
}
function textColor(s?: HealthStatus): string {
  return s === 'Normal' || s === 'None' || s === undefined
    ? ''
    : `text-${statusColor(s)}`;
}

// This machine's traffic, in Mbit/s: every interface on this network together, now and at its peak in the last hour
function traffic_(kind: MeasurementKind) {
  // an interface's samples, and its siblings', are read together: a few seconds apart at most
  const sums = groupByGaps(samplesOf(recent.value ?? [], kind), 3000).map(
    (g) => (g.reduce((sum, s) => sum + (s.value ?? 0), 0) * 8) / 1e6
  );
  return {
    now: sums[sums.length - 1],
    peak: sums.length > 0 ? Math.max(...sums) : undefined,
    line: sums,
  };
}
const received = computed(() => traffic_('Bytes-Received'));
const sent = computed(() => traffic_('Bytes-Sent'));
function mbits(v?: number): string {
  return v === undefined ? '-' : v < 10 ? v.toFixed(2) : v.toFixed(0);
}

const kGuessText_ =
  'WTF cannot yet see how a device is connected. A wire answers a ping in under a millisecond or so, Wi-Fi takes ' +
  'longer: so a device that usually answers in under 2.5 ms is shown as wired, and a slower one as on Wi-Fi. That takes ' +
  'a day of measurements. Where it is wrong, say so on the page of the device (its Connection).';

const own = computed(() => ownLink(recent.value ?? []));

function deviceAt_(address: string): IDevice | undefined {
  return props.devices.find((d) =>
    Object.values(d.attachedNetworks ?? {}).some((a) =>
      (a.localAddresses ?? []).includes(address)
    )
  );
}

// Not every watched device is known yet: each may be in any layer, so none is judged from the others alone
const waiting = computed(
  () =>
    props.devicesLoading &&
    (health.value?.watchedDevices ?? []).some(
      (h) => deviceAt_(h.targets?.[0] ?? '') === undefined
    )
);
const accessPointIDs = computed(() =>
  accessPoints(props.devices, recent.value ?? [])
);
function knownLayer_(h: IProbedHealth): LayerKind | undefined {
  const device = deviceAt_(h.targets?.[0] ?? '');
  if (waiting.value) {
    return 'NotKnown';
  }
  if (device && accessPointIDs.value.has(device.id)) {
    return 'AccessPoints';
  }
  switch (device?.userOverrides?.connection) {
    case 'Wired':
      return 'Wired';
    case 'Wi-Fi':
      return 'WiFi';
  }
  return undefined; // 'Both' too: each of its addresses is guessed
}
function pingsSay_(h: IProbedHealth): LayerKind | undefined {
  const address = h.targets?.[0] ?? '';
  return layerFromPings(deviceAt_(address), address);
}
const layers = computed(
  () =>
    health.value && layersOf(health.value, own.value, knownLayer_, pingsSay_)
);
const layerStatuses = computed(() =>
  health.value && layers.value
    ? statusesOf(health.value, layers.value, own.value)
    : { wifi: 'None' as const, base: 'None' as const }
);
const headline = computed(
  () =>
    health.value &&
    layers.value &&
    !waiting.value &&
    verdict(health.value, layers.value, own.value)
);

// A device's name, short enough for a list: without the local domain, or the ID a Sonos ends its name with
function shortName_(name: string): string {
  return name.replace(/ - RINCON_\w+$/, '').replace(/\.(lan|local|home)$/, '');
}

// Watched devices as shown: their names (with the address's end, where several have one name), and how each is doing
function deviceItems_(devices: IProbedHealth[]) {
  const named = devices.map((h) => {
    const target = h.targets?.[0] ?? '';
    const device = deviceAt_(target);
    return {
      target,
      fullName: device?.name ?? target,
      name: device ? shortName_(device.name) : target,
      link: device ? `/#/device/${device.id}` : undefined,
      health: h,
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

// One line: a part of a layer
interface IRow {
  key: string;
  name: string;
  status: HealthStatus;
  value: string;
  more?: string; // beside the value, in small print
  title?: string; // what it was judged by
  bursts: IBurst[];
  text?: string; // what was probed
  textTitle?: string;
  textLink?: string;
  guessed?: boolean; // which devices are in it is a guess
  devices?: ReturnType<typeof deviceItems_>;
}

// the public hosts to draw: one never answering would mark every burst as losing probes - unless none answers
function answeringHosts_(): string[] {
  const answering = publicHosts.value.filter((h) => h.status !== 'Down');
  return (answering.length > 0 ? answering : publicHosts.value).flatMap(
    (h) => h.targets ?? []
  );
}

function hopRow_(kind: HopKind): IRow {
  const h = health.value?.hops.find((h) => h.kind === kind);
  const router =
    kind === 'Gateway' ? deviceAt_(h?.targets?.[0] ?? '') : undefined;
  return {
    key: kind,
    name: kHopNames_[kind],
    status: h?.status ?? 'None',
    value: healthText(h),
    more: usualText(h),
    title: kind === 'Internet' ? publicHostsTitle_() : limitsTitle(h),
    bursts: burstsOf(
      recent.value ?? [],
      kind,
      kind === 'Internet' ? answeringHosts_() : undefined
    ),
    text:
      router && router.name !== targetsText(kind, h)
        ? `${router.name} (${targetsText(kind, h)})`
        : targetsText(kind, h),
    textTitle: targetsTitle(kind, h),
    textLink: router ? `/#/device/${router.id}` : undefined,
  };
}
// none where no device there is watched
function devicesRow_(kind: LayerKind, name: string): IRow[] {
  const layer = layers.value?.[kind];
  return layer === undefined || layer.devices.length === 0
    ? []
    : [
        {
          key: kind,
          name,
          status: layer.status,
          value: layer.summary,
          bursts: burstsOf(
            recent.value ?? [],
            'Device',
            layer.devices.flatMap((d) => d.targets ?? [])
          ),
          guessed: kind === 'Wired' || kind === 'WiFi',
          devices: deviceItems_(layer.devices),
        },
      ];
}
function ownWiFiRow_(): IRow[] {
  const wifi = own.value.wifi;
  if (wifi === undefined) {
    return [];
  }
  // On Wi-Fi alone, the way to the router is judged, and it is this Wi-Fi. Otherwise nothing judges it yet.
  const toRouter = own.value.wired
    ? undefined
    : health.value?.hops.find((h) => h.kind === 'Gateway');
  const ms = wifi.bursts[wifi.bursts.length - 1]?.roundTripMS;
  return [
    {
      key: 'OwnWiFi',
      name: "{host}'s Wi-Fi",
      status: toRouter?.status ?? 'None',
      value: toRouter
        ? healthText(toRouter)
        : typeof ms === 'number'
        ? `${ms.toFixed(1)} ms`
        : 'no answer',
      more: toRouter ? usualText(toRouter) : 'to your router',
      title: `Its last round trip to your router, over the Wi-Fi${
        toRouter ? `\n${limitsTitle(toRouter) ?? ''}` : ''
      }`,
      bursts: wifi.bursts,
      text: [
        wifi.signalPercent === undefined
          ? undefined
          : `signal ${wifi.signalPercent.toFixed(0)}%`,
        wifi.receiveBitsPerSecond === undefined
          ? undefined
          : `receives at ${mbits(wifi.receiveBitsPerSecond / 1e6)} Mbit/s`,
      ]
        .filter((x) => x)
        .join(', '),
      textTitle: 'As its Wi-Fi card reports them: the last 5 minutes',
    },
  ];
}

const kHopNames_: Record<HopKind, string> = {
  Gateway: 'Your router',
  ISP: 'Your ISP',
  Internet: 'The internet',
  DNS: 'DNS',
};

// What was wrong with the devices of a layer in trouble, a line each
function devicesTrouble_(layer: ILayer): string[] {
  return inTrouble(layer.status)
    ? deviceItems_(layer.devices)
        .filter((d) => inTrouble(d.health.status))
        .map((d) => troubleText_(d.name, d.health))
    : [];
}
function troubleText_(name: string, h: IProbedHealth): string {
  return [`${name}: ${healthText(h)}`, usualText(h)]
    .filter((x) => x)
    .join(', ');
}

interface ILastDay_ {
  wifi: IPastBlock[];
  base: IPastBlock[];
}
// The last 24 hours of the two layers, each judged as it is now - with the devices where they are now, and this machine
// linked as it is now: what is stored does not say
const lastDay = computed((): ILastDay_ | undefined => {
  const now = health.value;
  if (
    !props.shown.includes('lastDay') ||
    past.value === undefined ||
    past.value.length === 0 ||
    now === undefined ||
    waiting.value
  ) {
    return undefined;
  }
  const text = (status: HealthStatus, trouble: string[]) =>
    [kStatusWords_[status].toLowerCase(), ...trouble].join('\n');
  const judge = (key: 'wifi' | 'base') => (h: INetworkHealth) => {
    const ofThen = layersOf(h, own.value, knownLayer_, pingsSay_);
    const status = statusesOf(h, ofThen, own.value)[key];
    // on Wi-Fi alone, the way to the router is the Wi-Fi's
    const hops = h.hops.filter(
      (x) =>
        inTrouble(x.status) &&
        (x.kind === 'Gateway' && !own.value.wired ? 'wifi' : 'base') === key
    );
    const trouble = [
      ...hops.map((x) => troubleText_(kHopNames_[x.kind as HopKind], x)),
      ...(key === 'base'
        ? devicesTrouble_(ofThen.Wired)
        : [
            ...devicesTrouble_(ofThen.AccessPoints),
            ...devicesTrouble_(ofThen.WiFi),
          ]),
    ];
    return {
      status,
      text:
        key === 'base' && status === 'None' && h.status !== 'None'
          ? 'not known, as the Wi-Fi it is seen through was in trouble'
          : text(status, inTrouble(status) ? trouble : []),
    };
  };
  return {
    wifi: pastBlocks(past.value, now, judge('wifi')),
    base: pastBlocks(past.value, now, judge('base')),
  };
});

// The measurements of then: the DNS lookups' where those alone were slow
const router = useRouter();
function showThen_(b: IPastBlock) {
  const slow = (b.health?.hops ?? []).filter((h) => inTrouble(h.status));
  void router.push({
    path: '/measurements',
    query: {
      network: props.network.id,
      tab:
        slow.length > 0 && slow.every((h) => h.kind === 'DNS')
          ? 'dns'
          : 'roundTrip',
      at: new Date(Math.min((b.start + b.end) / 2, Date.now())).toISOString(),
    },
  });
}

const kStatusWords_: Record<HealthStatus, string> = {
  None: 'Not measured',
  Normal: 'Normal',
  Slow: 'Slow',
  Bad: 'In trouble',
  Down: 'Down',
};

// The two layers, each from what others depend on to the devices: so with the base first, from the internet to the Wi-Fi in
// one path. Then any devices in neither
const sections = computed(() => {
  if (layers.value === undefined) {
    return [];
  }
  const status = layerStatuses.value;
  const wifiFirst = props.onTop === 'Wi-Fi';
  const hidden = status.base === 'None' && inTrouble(status.wifi);
  const result = [
    {
      key: 'base',
      name: 'Wired network and internet',
      measuredFrom: own.value.wired,
      status: status.base,
      lastDay: lastDay.value?.base,
      word: hidden ? 'Not known' : kStatusWords_[status.base],
      note: hidden
        ? `seen only through the Wi-Fi ${
            wifiFirst ? 'above' : 'below'
          }, which is in trouble`
        : health.value && stillLearning(health.value)
        ? 'still learning what is usual on this network: that takes a day'
        : undefined,
      rows: [
        hopRow_('Internet'),
        hopRow_('DNS'),
        hopRow_('ISP'),
        hopRow_('Gateway'),
        ...devicesRow_('Wired', 'Wired devices'),
      ],
      empty: '',
    },
    {
      key: 'wifi',
      name: 'Wi-Fi',
      measuredFrom: own.value.wifi !== undefined,
      status: status.wifi,
      lastDay: lastDay.value?.wifi,
      word:
        status.wifi === 'None' && own.value.wifi
          ? 'Not judged yet'
          : kStatusWords_[status.wifi],
      note:
        inTrouble(status.base) && !inTrouble(status.wifi)
          ? `the trouble ${wifiFirst ? 'below' : 'above'} affects it too`
          : own.value.wifi === undefined
          ? 'judged only by other devices, as {host} is not on it'
          : undefined,
      rows: [
        ...devicesRow_('AccessPoints', 'Access points'),
        ...ownWiFiRow_(),
        ...devicesRow_(
          'WiFi',
          own.value.wifi ? 'Other devices on it' : 'Devices on it'
        ),
      ],
      empty: 'No device on it is watched',
    },
  ];
  if (wifiFirst) {
    result.reverse();
  }
  const others = devicesRow_('NotKnown', 'Other devices');
  return others.length === 0
    ? result
    : [
        ...result,
        {
          key: 'other',
          name: undefined, // no layer: just the line
          measuredFrom: false,
          status: 'None' as const,
          lastDay: undefined,
          word: '',
          note: undefined,
          rows: others.map((o) => ({
            ...o,
            text: waiting.value
              ? 'loading'
              : own.value.wired
              ? 'wired or on Wi-Fi: not known yet'
              : 'wired or on Wi-Fi: not known, seen only through the Wi-Fi of {host}',
            devices: waiting.value ? undefined : o.devices,
          })),
          empty: '',
        },
      ];
});

const deviceCount = computed(
  () => GetDeviceIDsInNetwork(props.network, props.devices).length
);
const ispText = computed(() =>
  [
    props.network.internetServiceProvider?.name,
    FormatLocation(props.network.geographicLocation) ?? undefined,
  ]
    .filter((x) => x)
    .join(' - ')
);
</script>

<template>
  <q-card class="pageCard q-px-md q-py-sm">
    <div class="row items-center q-mb-xs">
      <div class="col">
        <a
          class="text-subtitle1 text-weight-medium"
          :href="GetNetworkLink(network)"
          >{{ GetNetworkName(network) }}</a
        >
        <span v-if="ispText" class="q-ml-sm text-caption text-grey-7">{{
          ispText
        }}</span>
      </div>
      <div class="col-auto">
        <q-badge
          :color="stale ? 'grey' : statusColor(headline?.status)"
          class="text-body2 q-px-sm q-py-xs"
        >
          {{ headline?.text ?? (loadError ? 'Unknown' : 'Loading') }}
        </q-badge>
      </div>
    </div>

    <div v-if="errorText" class="text-negative q-mb-xs">
      {{ errorText }}
    </div>
    <div :class="{ stale: stale }">
      <div v-for="s in sections" :key="s.key" class="layer" :class="s.key">
        <div v-if="s.name">
          <span class="text-weight-medium">{{ s.name }}</span>
          <q-badge :color="statusColor(s.status)" class="q-ml-sm">{{
            s.word
          }}</q-badge>
          <HostText
            v-if="s.note"
            class="q-ml-sm small"
            :text="s.note"
            :host="host"
          />
          <span v-if="s.measuredFrom" class="q-ml-md small text-grey-7"
            ><q-icon name="computer" class="q-mr-xs" />
            <HostText text="measured from {host}" :host="host"
          /></span>
        </div>
        <HealthStrip
          v-if="s.lastDay"
          class="q-my-xs"
          :blocks="s.lastDay"
          @pick="showThen_"
        />
        <div
          v-else-if="s.key === 'base' && past?.length === 0"
          class="small text-grey-7"
        >
          The last 24 hours will be here in a few minutes: WTF has just started
        </div>
        <div v-if="s.rows.length === 0" class="small text-grey-7">
          {{ s.empty }}
        </div>
        <div v-else class="rows">
          <template v-for="row in s.rows" :key="row.key">
            <div>
              <q-icon
                name="circle"
                size="9px"
                class="q-mr-sm"
                :color="statusColor(row.status)"
              />
              <HostText :text="row.name" :host="host" />
              <span v-if="row.guessed" class="text-grey-7">
                <q-icon name="help_outline" />
                <q-tooltip max-width="30em">{{ kGuessText_ }}</q-tooltip>
              </span>
            </div>
            <div>
              <q-tooltip v-if="row.title">{{ row.title }}</q-tooltip>
              <span :class="textColor(row.status)">{{ row.value }}</span>
              <span
                v-if="
                  row.more && (row.key === 'OwnWiFi' || shown.includes('usual'))
                "
                class="q-ml-xs small text-grey-7"
                >{{ row.more }}</span
              >
            </div>
            <Sparkline
              v-if="shown.includes('graphs')"
              class="rowLine"
              :values="row.bursts.map((b) => b.roundTripMS)"
              :marks="row.bursts.map(lostText)"
              :width="110"
              :height="17"
            />
            <span v-else />
            <div class="rowDetail small">
              <span v-if="row.text" class="q-mr-md text-grey-7">
                <q-tooltip v-if="row.textTitle">{{ row.textTitle }}</q-tooltip>
                <a v-if="row.textLink" :href="row.textLink">{{ row.text }}</a>
                <HostText v-else :text="row.text" :host="host" />
              </span>
              <!-- one as usual is just its name, unless asked: how long it took is in its tooltip -->
              <span
                v-for="d in row.devices ?? []"
                :key="d.target"
                class="device"
                ><q-tooltip>{{
                  `${d.fullName} (${d.target}): ${healthText(
                    d.health
                  )}\n${limitsTitle(d.health)}`
                }}</q-tooltip>
                <a v-if="d.link" :href="d.link">{{ d.name }}</a
                ><template v-else>{{ d.name }}</template
                ><span
                  v-if="
                    d.health.status !== 'Normal' ||
                    shown.includes('deviceTimes')
                  "
                  class="q-ml-xs"
                  :class="textColor(d.health.status)"
                >
                  {{ healthText(d.health) }}</span
                ></span
              >
            </div>
          </template>
        </div>
      </div>
    </div>

    <div class="row items-center small q-mt-xs">
      <div
        v-if="shown.includes('traffic')"
        class="col row items-center"
        :class="{ stale: stale }"
      >
        <span class="q-mr-sm"
          ><HostText text="{host}'s traffic" :host="host" />: in
          {{ mbits(received.now) }} / out {{ mbits(sent.now) }} Mbit/s, peak
          {{ mbits(received.peak) }} / {{ mbits(sent.peak) }} in the last
          hour</span
        >
        <Sparkline
          :values="received.line"
          :width="160"
          :height="17"
          color="#00b894"
        />
      </div>
      <div class="col-auto">
        <a :href="GetDevicesForNetworkLink(network)"
          >{{ deviceCount }} {{ PluralizeNoun('device', deviceCount) }}</a
        >
        <span class="q-mx-sm text-grey-5">|</span>
        <a :href="`/#/measurements?network=${network.id}`">Measurements</a>
      </div>
    </div>
  </q-card>
</template>

<style scoped>
.stale {
  opacity: 0.4;
}
.small {
  font-size: 12px;
}

/* the two layers, joined */
.layer {
  border: 1px solid #cfd8dc;
  padding: 0.3em 0.8em;
  font-size: 13px;
  line-height: 1.4;
}
.layer.base {
  background: #f7f7f7;
}
.layer.wifi {
  background: #f3f8fe;
}
.layer + .layer {
  border-top: none;
}
.layer:first-child {
  border-radius: 6px 6px 0 0;
}
.layer:nth-child(2) {
  border-radius: 0 0 6px 6px;
}
.layer.other {
  border-color: transparent;
}

/* a line: its name, how it is doing, the last hour, and what was probed */
.rows {
  display: grid;
  grid-template-columns: 12em 13em max-content minmax(0, 1fr);
  column-gap: 1em;
  row-gap: 1px;
  align-items: center;
}
.device {
  display: inline-block;
  margin-right: 1.2em;
}

/* too narrow for that: what was probed goes below */
@media (max-width: 900px) {
  .rows {
    grid-template-columns: max-content minmax(0, 1fr) max-content;
    column-gap: 0.7em;
  }
  .rowDetail {
    grid-column: 1 / -1;
    margin: 0 0 0.3em 1.2em;
  }
}
</style>
