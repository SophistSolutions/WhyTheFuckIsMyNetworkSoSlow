<script setup lang="ts">
/**
 *  The Measurements page: one local day's measurements (GET /api/v1/measurements?day= - its days are UTC, so the two the
 *  local day overlaps are read), as charts - the round-trip times (a statistic of each interval's burst) of what is probed,
 *  a layer at a time, under how that layer was doing (ProbedRows), and how long DNS lookups took; then what is read from
 *  this host's OS, its Wi-Fi and traffic - and a summary of each series. Today's refreshes every minute. With ?device=ID or
 *  ?network=ID, only that device's or network's (from its measurements API); ?tab= opens a tab, ?layer= charts that layer
 *  (base or wifi), and ?at= (ISO 8601) opens that time's day.
 */
import { DateTime } from 'luxon';
import { useQuasar } from 'quasar';
import {
  computed,
  onMounted,
  onUnmounted,
  ref,
  shallowRef,
  toRaw,
  watch,
} from 'vue';
import { useRoute, useRouter } from 'vue-router';

import EChart from 'components/EChart.vue';
import EventBox from 'components/EventBox.vue';
import HealthDays from 'components/HealthDays.vue';
import HostText from 'components/HostText.vue';
import MeasurementsCard from 'components/MeasurementsCard.vue';
import MeasurementsDetails from 'components/MeasurementsDetails.vue';
import StripLine from 'components/StripLine.vue';
import { IDevice } from 'src/models/device/IDevice';
import { IMeasurementDay, MeasurementKind } from 'src/models/IMeasurements';
import { INetwork } from 'src/models/network/INetwork';
import { GetNetworkName } from 'src/models/network/Utils';
import {
  fetchAllDevices,
  fetchAllNetworks,
  fetchDevice,
  fetchMeasurements,
  fetchNetwork,
  MeasurementsOf,
} from 'src/proxy/API';
import { useNetStateStore } from 'src/stores/Net-State-store';
import {
  chartValue,
  colored,
  color,
  deviceNamesOf,
  fetchHost,
  fetchInterfaceNames,
  formatValue,
  INames,
  inColor,
  IPoint,
  IReadoutParam,
  ISeries,
  kDNSKinds,
  kFailedLookupMarksName,
  kGrid,
  kKindNames,
  kProbedKinds,
  kTrafficKinds,
  kTroubleKinds,
  lineData,
  legendWithKeyFirst,
  lossMarks,
  lossPercent,
  networkNamesOf,
  readoutHTML,
  readoutTooltip,
  roundTripText,
  seriesOfDays,
  seriesOfKinds,
  shortName,
  showSymbol,
  utcDaysOf,
} from 'src/utils/Measurements';
import { eventsOf, openEventBox, refreshEvents } from 'src/utils/Events';
import { clockText } from 'src/utils/Linguistics';
import { IDayBlocks, IPastBlock, zoomedTo } from 'src/utils/Health';
import { LayerName, textColor } from 'src/utils/NetworkParts';
import { useProbedRows } from 'src/utils/ProbedRows';
import { useViewOptions } from 'src/utils/ViewOptions';

type Statistic_ = 'average' | 'p95' | 'min' | 'max';
const kStatistics_: { label: string; value: Statistic_ }[] = [
  { label: 'Average', value: 'average' },
  { label: 'p95', value: 'p95' },
  { label: 'Min', value: 'min' },
  { label: 'Max', value: 'max' },
];

const kRefreshInterval_ = 60 * 1000;

// The page's tabs - one per section, and All for every section at once
type Tab_ = 'roundTrip' | 'dns' | 'wifi' | 'traffic' | 'bySeries' | 'all';
const kTabs_: { name: Tab_; label: string }[] = [
  { name: 'roundTrip', label: 'Round-trip time and loss' },
  { name: 'dns', label: 'DNS' },
  { name: 'wifi', label: 'Wi-Fi' },
  { name: 'traffic', label: 'Traffic' },
  { name: 'bySeries', label: 'By series' },
  { name: 'all', label: 'All' },
];

const route = useRoute();
const router = useRouter();
// the time whose day to open, if the link names one (as the home page's does)
const linkedTime =
  typeof route.query.at === 'string'
    ? DateTime.fromISO(route.query.at).toLocal()
    : undefined;
const day = shallowRef(
  (linkedTime?.isValid ? linkedTime : DateTime.local()).startOf('day')
);
// The tab and the statistic last shown - kept in this browser (the day shown starts at today)
const pageUserOptions = useViewOptions('Measurements-Page-User-Options', {
  Tab: 'roundTrip' as Tab_,
  Statistic: 'average' as Statistic_,
  Layer: 'base' as LayerName,
  // the strips over the round-trip chart: of each thing charted too, not only of all of them together - and of the last 7
  // days, not only of the one charted
  EachOne: false,
  Week: false,
});
// one stored that is no longer a choice ('averageMS', before WTF 1.0d22) is the default
if (!kTabs_.some((t) => t.name === pageUserOptions.value.Tab)) {
  pageUserOptions.value.Tab = 'roundTrip';
}
if (!kStatistics_.some((s) => s.value === pageUserOptions.value.Statistic)) {
  pageUserOptions.value.Statistic = 'average';
}
// Today's last hour - each probe and each reading, which WTF keeps in memory - in place of the day's charts
const lastHour = ref(false);
const kLastHourSections_ = ['roundTrip', 'dns', 'wifi', 'traffic'] as const;
const lastHourSections = computed(() =>
  kLastHourSections_.filter(
    (s) =>
      pageUserOptions.value.Tab === s ||
      pageUserOptions.value.Tab === 'all' ||
      pageUserOptions.value.Tab === 'bySeries'
  )
);
// whether the day's charts show tab
function shows_(tab: Tab_): boolean {
  return (
    !lastHour.value &&
    (pageUserOptions.value.Tab === tab || pageUserOptions.value.Tab === 'all')
  );
}
const statistic = computed(() => pageUserOptions.value.Statistic);
const documents = ref<IMeasurementDay[]>([]);
const interfaceNames = ref(new Map<string, string>()); // by ID, lower case
const loading = ref(false);
const loadError = ref<string | undefined>();

const dayEnd = computed(() => day.value.plus({ days: 1 }));
const isToday = computed(() =>
  day.value.equals(DateTime.local().startOf('day'))
);
const dayTitle = computed(() => day.value.toLocaleString(DateTime.DATE_HUGE));

// The device or network whose measurements are shown (the route's ?device= or ?network=) - every one's, if neither.
// And the tab to open on, if the link names one (as the device and network pages' does)
const linkedTab = route.query.tab;
if (typeof linkedTab === 'string' && kTabs_.some((t) => t.name === linkedTab)) {
  pageUserOptions.value.Tab = linkedTab as Tab_;
}
if (route.query.layer === 'wifi' || route.query.layer === 'base') {
  pageUserOptions.value.Layer = route.query.layer;
}
const measuredOf = computed((): MeasurementsOf | undefined => {
  const q = route.query;
  if (typeof q.device === 'string') {
    return { device: q.device };
  }
  if (typeof q.network === 'string') {
    return { network: q.network };
  }
  return undefined;
});
const measuredOfName = ref<string | undefined>();
const measuredOfLink = computed(() => {
  const of = measuredOf.value;
  return of === undefined
    ? undefined
    : 'device' in of
    ? `/device/${of.device}`
    : `/network/${of.network}`;
});
async function loadMeasuredOfName() {
  const of = measuredOf.value;
  measuredOfName.value = undefined;
  try {
    if (of !== undefined) {
      const name =
        'device' in of
          ? (await fetchDevice(of.device)).name
          : GetNetworkName(await fetchNetwork(of.network));
      if (of === measuredOf.value) {
        measuredOfName.value = name; // unless another's measurements are shown by now
      }
    }
  } catch {
    // shown as "this device" or "this network"
  }
}
const measuredOfText = computed(() =>
  measuredOf.value === undefined
    ? ''
    : measuredOfName.value ??
      ('device' in measuredOf.value ? 'this device' : 'this network')
);
function showAll() {
  void router.replace({ path: '/measurements' });
}

// Loads are numbered, and only the latest one's answer is shown: an earlier one, for the day or device shown before,
// can answer after it
let lastLoad_ = 0;
async function load() {
  const thisLoad = ++lastLoad_;
  loading.value = true;
  try {
    const of = measuredOf.value;
    const results = await Promise.all(
      utcDaysOf(day.value, dayEnd.value).map((d) => fetchMeasurements(d, of))
    );
    if (thisLoad === lastLoad_) {
      documents.value = results.flat();
      loadError.value = undefined;
    }
  } catch (e) {
    if (thisLoad === lastLoad_) {
      loadError.value = e instanceof Error ? e.message : String(e);
    }
  } finally {
    if (thisLoad === lastLoad_) {
      loading.value = false;
    }
  }
}

// what the series are named by (INames), and the machine they are measured from
// The networks, and the devices: as another page read them, if one did - so this one, opened from the home page, need not wait
const store = useNetStateStore();
const networks = shallowRef<INetwork[] | undefined>(
  store.getLoading_Networks.numberOfTimesLoaded > 0
    ? store.getAvailableNetworks.map((n) => toRaw(n))
    : undefined
);
const devices = shallowRef<IDevice[] | undefined>(
  store.getLoading_Devices.numberOfTimesLoaded > 0
    ? store.getDevices.map((d) => toRaw(d))
    : undefined
);
const networkNames = computed(() => networkNamesOf(networks.value ?? []));
const host = ref<{ id: string; name: string } | undefined>();
function loadNames() {
  void fetchInterfaceNames().then((names) => (interfaceNames.value = names));
  void loadNetworks();
  void loadDevices();
  void loadHost();
}
// if it fails, networks are shown by their addresses, and devices by theirs
async function loadNetworks() {
  networks.value ??= await fetchAllNetworks().catch(() => []);
}
async function loadDevices() {
  devices.value ??= await fetchAllDevices().catch(() => []);
}
async function loadHost() {
  host.value = await fetchHost();
}

// the devices are for the watched ones' names, and how they are connected
const needsDevices = computed(() =>
  documents.value.some((d) => d.series.kind === 'Device')
);
const deviceNames = computed(() => deviceNamesOf(devices.value ?? []));
const names = computed(
  (): INames => ({
    interfaces: interfaceNames.value,
    devices: deviceNames.value,
    networks: networkNames.value,
    host: host.value?.name,
  })
);

function previousDay() {
  day.value = day.value.minus({ days: 1 });
  lastHour.value = false;
}
function nextDay() {
  day.value = day.value.plus({ days: 1 });
}
function today() {
  day.value = DateTime.local().startOf('day');
}

let refreshTimer: ReturnType<typeof setInterval> | undefined;
onMounted(() => {
  void load();
  loadNames();
  void loadMeasuredOfName();
  void refreshEvents();
  refreshTimer = setInterval(() => {
    void refreshEvents();
    // not while a load runs: this one would discard it, so a load slower than the interval would never be shown
    if (isToday.value && !loading.value) {
      void load();
      probedRows.refresh();
    }
    if (host.value === undefined) {
      void loadHost(); // till WTF's database has loaded, its device has no ID
    }
  }, kRefreshInterval_);
});
onUnmounted(() => clearInterval(refreshTimer));
watch(day, () => {
  documents.value = [];
  void load();
});
watch(measuredOf, () => {
  documents.value = [];
  void load();
  void loadMeasuredOfName();
});

const allSeries = computed(() =>
  seriesOfDays(documents.value, day.value, dayEnd.value, names.value)
);

// The last 7 days, the latest last: up to today, or to the day shown, if that is not one of them
const week = computed(() => {
  const today = DateTime.local().startOf('day');
  const last = day.value < today.minus({ days: 6 }) ? day.value : today;
  return Array.from({ length: 7 }, (_, i) => last.minus({ days: 6 - i }));
});

// What is probed, a layer of it at a time
const probedRows = useProbedRows({
  series: () => allSeries.value,
  day: () => day.value,
  networks: () => networks.value,
  devices: () => (needsDevices.value ? devices.value : []),
  onlyNetwork: () => {
    const of = measuredOf.value;
    return of !== undefined && 'network' in of ? of.network : undefined;
  },
  alone: () => measuredOf.value !== undefined && 'device' in measuredOf.value,
  layer: pageUserOptions.value.Layer,
  otherDays: () =>
    shows_('roundTrip') && pageUserOptions.value.Week ? week.value : [],
});
const probedLines = probedRows.lines;
const shownNetworks = computed(() => [
  ...new Set(
    probedRows.groups.value.flatMap((g) => (g.network ? [g.network] : []))
  ),
]);
// the events of the network whose strips are shown - and for the other charts, of every network shown
const events = computed(() => eventsOf(probedRows.group.value?.network?.id));
const shownEvents = computed(() => {
  const ids = shownNetworks.value.map((n) => n.id);
  return ids.length === 0
    ? eventsOf(undefined)
    : [...new Set(ids.flatMap(eventsOf))].sort(
        (a, b) => Date.parse(a.when) - Date.parse(b.when)
      );
});
// The one of them chosen, by clicking its name, if any: the chart, the days and the details are then of it alone
const onlyKey = ref<string>();
const only = computed(() =>
  probedRows.rows.value.find((r) => r.key === onlyKey.value)
);
function toggleOnly_(key: string | undefined) {
  onlyKey.value = only.value?.key === key ? undefined : key;
}
const shownLines = computed(() =>
  probedLines.value.filter((l) => !only.value || l.rowKey === only.value.key)
);
function choose_(key: string) {
  onlyKey.value = undefined;
  probedRows.choose(key);
  const layer = probedRows.group.value?.layer;
  if (layer !== undefined) {
    pageUserOptions.value.Layer = layer;
  }
}

const seriesById = computed(
  () =>
    new Map([...allSeries.value, ...probedLines.value].map((s) => [s.id, s]))
);

function seriesOf_(kinds: MeasurementKind[]): ISeries[] {
  return seriesOfKinds(allSeries.value, kinds);
}
const probed = computed(() => seriesOf_(kProbedKinds));
const dns = computed(() => seriesOf_(kDNSKinds));
const wifiSignal = computed(() => seriesOf_(['WiFi-Signal-Quality']));
const wifiRates = computed(() =>
  seriesOf_(['WiFi-Receive-Rate', 'WiFi-Transmit-Rate'])
);
// traffic through networks with a gateway; one inside this host (docker's) is in the table only
const traffic = computed(() =>
  seriesOf_(kTrafficKinds).filter((s) => s.onGatewayNetwork)
);
// errors, drops and retransmits - those with any
const trouble = computed(() =>
  seriesOf_(kTroubleKinds).filter((s) => s.points.some((p) => (p.max ?? 0) > 0))
);
const readFromOS = computed(() =>
  allSeries.value.filter(
    (s) => !kProbedKinds.includes(s.kind) && !kDNSKinds.includes(s.kind)
  )
);
const hasTroubleSeries = computed(() =>
  allSeries.value.some((s) => kTroubleKinds.includes(s.kind))
);

// why the tab shown has nothing, on a day with measurements (one with none says so for every tab)
const emptyTabMessage = computed((): string | undefined => {
  if (loading.value || allSeries.value.length === 0) {
    return undefined;
  }
  if (measuredOf.value !== undefined) {
    const has = {
      roundTrip: probed.value.length > 0,
      dns: dns.value.length > 0,
      wifi: wifiSignal.value.length > 0,
      traffic: traffic.value.length > 0 || hasTroubleSeries.value,
    };
    const tab = pageUserOptions.value.Tab;
    return tab in has && !has[tab as keyof typeof has]
      ? `None of these measured of ${measuredOfText.value} on this day.`
      : undefined;
  }
  switch (pageUserOptions.value.Tab) {
    case 'roundTrip':
      return probed.value.length > 0
        ? undefined
        : 'Nothing probed on this day. What is probed is in Settings; on Linux without root, the system may not allow probes.';
    case 'dns':
      return dns.value.length > 0
        ? undefined
        : 'No DNS lookups timed on this day: WTF times some with each burst of probes, unless DNS is off in Settings.';
    case 'wifi':
      return wifiSignal.value.length > 0
        ? undefined
        : "No Wi-Fi read on this day: WTF reads a connected Wi-Fi interface's signal quality and link rates, unless Wi-Fi is off in Settings.";
    case 'traffic':
      return traffic.value.length > 0 || hasTroubleSeries.value
        ? undefined
        : 'No traffic read on this day: WTF reads it on Windows and Linux, unless Traffic is off in Settings.';
    default:
      return undefined;
  }
});

// The charts, each with its series' IDs suffixed by its name; those of one section share a time picked
type Chart_ = 'rtt' | 'dns' | 'signal' | 'rate' | 'traffic' | 'trouble';
type Section_ = 'probed' | 'dns' | 'wifi' | 'traffic';
function section_(chart: Chart_): Section_ {
  switch (chart) {
    case 'rtt':
      return 'probed';
    case 'dns':
      return 'dns';
    case 'signal':
    case 'rate':
      return 'wifi';
    default:
      return 'traffic';
  }
}
function seriesOfSection_(section: Section_): ISeries[] {
  switch (section) {
    case 'probed':
      return probedRows.rows.value.flatMap((r) => r.series);
    case 'dns':
      return dns.value;
    case 'wifi':
      return [...wifiSignal.value, ...wifiRates.value];
    default:
      return [...traffic.value, ...trouble.value];
  }
}

// a point's value as chart draws it, as text
function chartValueText_(chart: Chart_, s: ISeries, p: IPoint): string {
  switch (chart) {
    case 'rtt':
    case 'dns':
      return roundTripText(s.kind, p, p[statistic.value]);
    default:
      return formatValue(s.kind, p.average);
  }
}

// a row's name, as plain text (HostText shows it with a link)
function named_(name: string): string {
  return name.replace('{host}', host.value?.name ?? 'the machine WTF runs on');
}

// The hover readout: compact - each series' value, then its name - with the details a click away
function tooltip_(params: unknown): string {
  const list = params as IReadoutParam[];
  if (list.length === 0) {
    return '';
  }
  const lines = [];
  for (const param of list) {
    // a line is id-chart; the lost probes' key (lost) is no series of measurements
    const [id, chart] = param.seriesId.split('-') as [string, Chart_];
    const s = seriesById.value.get(id);
    const p = s?.points.find((x) => x.t === param.value[0]);
    if (s !== undefined && p !== undefined) {
      lines.push({
        color: param.color,
        value: chartValueText_(chart, s, p),
        name: named_(shortName(s)),
      });
    }
  }
  return readoutHTML(list[0].value[0], 'click for details', lines);
}

const commonOption = computed(() => ({
  animation: false,
  tooltip: readoutTooltip(tooltip_),
  legend: { top: 0, type: 'scroll' },
  xAxis: {
    type: 'time',
    min: day.value.toMillis(),
    max: dayEnd.value.toMillis(),
    axisLabel: { formatter: clockText },
  },
  dataZoom: [{ type: 'inside', filterMode: 'none' }],
}));

// The round-trip chart's plot area. The strips over it are as wide as it, with their names and values at
// its sides (StripLine): so it leaves them room there - but on a phone, where they go over each strip.
const $q = useQuasar();
const isNarrow = computed(() => $q.screen.width < 700);
const hasSeveralLines = computed(() =>
  probedRows.rows.value.some((r, i) => i > 0 || r.parts.length > 0)
);
const showsEach = computed(
  () => pageUserOptions.value.EachOne && hasSeveralLines.value
);
const showsWeek = computed(() => pageUserOptions.value.Week && hasStrips.value);
const probedGrid = computed(() => {
  const margins = isNarrow.value
    ? { left: 44, right: 24 } // less, and ECharts would narrow the plot area to fit the last time's label
    : {
        left:
          showsEach.value || only.value
            ? 244
            : hasSeveralLines.value
            ? 170
            : 110,
        right: 120,
      };
  return { ...margins, top: 30, bottom: 28 };
});
// the part of the day these charts are zoomed to, in % of it: the strips follow
const probedZoom = ref({ start: 0, end: 100 });
const probedRange = computed(() =>
  zoomedTo(
    { from: day.value.toMillis(), to: dayEnd.value.toMillis() },
    probedZoom.value
  )
);

// The time picked (clicked) on a chart: its details are shown under that chart, and it is marked on its section's
const pinned = ref<{ chart: Chart_; t: number } | undefined>();
watch(day, () => {
  pinned.value = undefined;
});
// the interval nearest x, of those the section's series have
function pin_(chart: Chart_, x: number) {
  let nearest: number | undefined;
  for (const s of seriesOfSection_(section_(chart))) {
    for (const p of s.points) {
      if (nearest === undefined || Math.abs(p.t - x) < Math.abs(nearest - x)) {
        nearest = p.t;
      }
    }
  }
  pinned.value = nearest === undefined ? undefined : { chart, t: nearest };
}
// A time to pick once its day is here
const toPick = ref<number>();
watch(
  () => toPick.value !== undefined && probedRows.rows.value.length > 0,
  (canPick) => {
    if (canPick && toPick.value !== undefined) {
      pin_('rtt', toPick.value);
      toPick.value = undefined;
    }
  }
);
// one of the week's
function showDay_(dayStart: number) {
  day.value = week.value.find((d) => d.toMillis() === dayStart) ?? day.value;
}
// a time on any day, from the week's strips
function pickOn_(dayStart: number, t: number) {
  if (dayStart === day.value.toMillis()) {
    pin_('rtt', t);
  } else {
    documents.value = []; // the day before's, till this one's come
    showDay_(dayStart);
    toPick.value = t;
  }
}
// given to every series of each chart, for one to have the line: the others, and that one when nothing is picked on its
// section, are given none, so one drawn before goes
function pinMark_(chart: Chart_, isOnThis: boolean) {
  const pin = pinned.value;
  const marked =
    isOnThis && pin !== undefined && section_(pin.chart) === section_(chart);
  return {
    markLine: {
      silent: true,
      symbol: 'none',
      animation: false,
      label: { show: false },
      lineStyle: { color: '#616161', type: 'dashed', width: 1 },
      data: marked ? [{ xAxis: pin.t }] : [],
    },
  };
}
const details = computed(() => {
  const pin = pinned.value;
  if (pin === undefined) {
    return undefined;
  }
  const section = section_(pin.chart);
  const list =
    section === 'probed' ? shownLines.value : seriesOfSection_(section);
  const rows = list.flatMap((s) => {
    const p = s.points.find((x) => x.t === pin.t);
    if (p === undefined) {
      return [];
    }
    const f = (v: number | undefined) => formatValue(s.kind, v);
    const cells =
      section === 'probed'
        ? [
            f(p.average),
            f(p.min),
            f(p.p95),
            f(p.max),
            f(p.jitter),
            `${Math.round(lossPercent(p))}% (${p.answered} of ${p.tried})`,
          ]
        : section === 'dns'
        ? [
            f(p.average),
            f(p.min),
            f(p.max),
            `${p.tried - p.answered} of ${p.tried}`,
          ]
        : [f(p.average), f(p.min), f(p.max), `${p.answered} of ${p.tried}`];
    return [
      {
        id: s.id,
        name:
          section === 'probed'
            ? named_(s.name)
            : section === 'dns'
            ? s.name
            : `${s.name}: ${kKindNames[s.kind]}`,
        detail:
          section === 'probed' && s.stored.target
            ? `${s.stored.target} - ${s.detail}`
            : s.detail,
        cells,
        intervalSeconds: p.intervalSeconds,
      },
    ];
  });
  const start = DateTime.fromMillis(pin.t);
  const end = start.plus({ seconds: rows[0]?.intervalSeconds ?? 0 });
  return {
    chart: pin.chart,
    title: `${start.toLocaleString(
      DateTime.TIME_SIMPLE
    )} to ${end.toLocaleString(DateTime.TIME_SIMPLE)}`,
    columns:
      section === 'probed'
        ? ['Probed', 'Average', 'Min', 'p95', 'Max', 'Jitter', 'Loss']
        : section === 'dns'
        ? ['Looked up', 'Average', 'Min', 'Max', 'Failed']
        : ['Read from the OS', 'Average', 'Min', 'Max', 'Samples'],
    rows,
  };
});

function dashed_(c: string, dash = 'solid') {
  const line = inColor(c);
  return { ...line, lineStyle: { ...line.lineStyle, type: dash } };
}
// chart's line per series, of its average (or as given), in its charted unit
function lines_(
  chart: Chart_,
  list: (ISeries & { color?: string; dash?: string })[],
  value?: (p: IPoint) => number | undefined,
  markedLine = 0 // which has the mark of the time picked
) {
  return list.map((s, i) => ({
    id: `${s.id}-${chart}`,
    name: s.name,
    type: 'line',
    showSymbol: showSymbol(s),
    connectNulls: false,
    ...(s.color ? dashed_(s.color, s.dash) : colored(i)),
    ...pinMark_(chart, i === markedLine),
    data: lineData(s, (p) => {
      const v = value ? value(p) : p.average;
      return v === undefined ? undefined : chartValue(s.kind, v);
    }),
  }));
}

// Times, as lines of the statistic chosen, with a mark where some were lost (keyName: what the marks are, in the legend).
// legendShown: whether the legend shows the marks' key (the lines hide their own marks)
function timesOption_(
  chart: Chart_,
  list: ISeries[],
  legendShown: Record<string, boolean>,
  keyName?: string
) {
  const value = (p: IPoint) => p[statistic.value];
  const marks = lossMarks(list, value, legendShown, keyName);
  const series = [
    ...lines_(chart, list, value).map((line, i) => ({
      ...line,
      markPoint: marks.markPointOf(list[i]),
    })),
    ...marks.key,
  ];
  return {
    ...commonOption.value,
    legend: legendWithKeyFirst(series),
    grid: kGrid,
    yAxis: {
      type: 'value',
      name: 'ms',
      min: 0,
      ...(marks.top === undefined ? {} : { max: marks.top }),
    },
    series,
  };
}
// The lost probes have no marks here: of several lines in trouble, they would hide the lines. The strips count them, and the
// readout and the details tell them.
const shownNames = computed(() => {
  const names = new Set(shownLines.value.map((l) => l.name));
  return Object.fromEntries(
    probedLines.value.map((l) => [l.name, names.has(l.name)])
  );
});
// A click on a name in the legend chooses it, as one in its row does, where the legend alone would hide it
function pickName_(shown: Record<string, boolean>) {
  toggleOnly_(
    probedLines.value.find((l) => shown[l.name] !== shownNames.value[l.name])
      ?.rowKey
  );
}
const roundTripOption = computed(() => {
  const grid = {
    ...probedGrid.value,
    bottom: showsEach.value ? 28 : 54,
  };
  return {
    ...commonOption.value,
    tooltip: readoutTooltip(tooltip_, grid),
    grid,
    // each one's row names its line, where shown
    legend: {
      show: !showsEach.value,
      bottom: 0,
      type: 'scroll',
      formatter: named_,
      selected: shownNames.value,
    },
    yAxis: { type: 'value', name: 'ms', min: 0 },
    series: lines_(
      'rtt',
      probedLines.value,
      (p) => p[statistic.value],
      Math.max(0, probedLines.value.indexOf(shownLines.value[0]))
    ),
  };
});
const dnsLegend = ref<Record<string, boolean>>({});
const dnsOption = computed(() =>
  timesOption_('dns', dns.value, dnsLegend.value, kFailedLookupMarksName)
);

const wifiSignalOption = computed(() => ({
  ...commonOption.value,
  grid: kGrid,
  yAxis: { type: 'value', name: '%', min: 0, max: 100 },
  series: lines_('signal', wifiSignal.value),
}));

// receive solid, transmit dashed, one color per Wi-Fi network
const wifiRatesOption = computed(() => {
  const names = [...new Set(wifiRates.value.map((s) => s.name))];
  return {
    ...commonOption.value,
    grid: kGrid,
    yAxis: { type: 'value', name: 'Mbit/s', min: 0 },
    series: wifiRates.value.map((s, i) => {
      const c = color(names.indexOf(s.name));
      return {
        id: `${s.id}-rate`,
        name: s.name,
        type: 'line',
        showSymbol: showSymbol(s),
        connectNulls: false,
        itemStyle: { color: c },
        lineStyle: {
          color: c,
          width: 2,
          type: s.kind === 'WiFi-Transmit-Rate' ? 'dashed' : 'solid',
        },
        ...pinMark_('rate', i === 0),
        data: lineData(s, (p) =>
          p.average === undefined ? undefined : chartValue(s.kind, p.average)
        ),
      };
    }),
  };
});

// received above the axis, sent below it, one color per interface
const trafficOption = computed(() => {
  const names = [...new Set(traffic.value.map((s) => s.name))];
  return {
    ...commonOption.value,
    grid: kGrid,
    yAxis: {
      type: 'value',
      name: 'Mbit/s',
      axisLabel: { formatter: (v: number) => `${Math.abs(v)}` },
    },
    series: traffic.value.map((s, i) => {
      const c = color(names.indexOf(s.name));
      const sign = s.kind === 'Bytes-Sent' ? -1 : 1;
      return {
        id: `${s.id}-traffic`,
        name: s.name,
        type: 'line',
        showSymbol: showSymbol(s),
        connectNulls: false,
        itemStyle: { color: c },
        lineStyle: { color: c, width: 2 },
        areaStyle: { color: c, opacity: 0.12 },
        ...pinMark_('traffic', i === 0),
        data: lineData(s, (p) =>
          p.average === undefined
            ? undefined
            : sign * chartValue(s.kind, p.average)
        ),
      };
    }),
  };
});

// The errors chart's legend lists every series above the plot, one to a line: their names are long, and a scrolling
// legend hides those that do not fit. The plot starts below it, so the chart is taller with more series. Each name starts
// with what it counts: a phone's width cuts off the end of a long one.
const kLegendLineHeight = 20;
const troublePlotTop = computed(
  () => 16 + trouble.value.length * kLegendLineHeight
);
const troubleOption = computed(() => ({
  ...commonOption.value,
  tooltip: readoutTooltip(tooltip_, { ...kGrid, top: troublePlotTop.value }),
  legend: { top: 0, left: 0, orient: 'vertical', itemGap: 6 },
  grid: { ...kGrid, top: troublePlotTop.value },
  yAxis: { type: 'value', min: 0 },
  series: lines_('trouble', trouble.value).map((line, i) => ({
    ...line,
    name: `${kKindNames[trouble.value[i].kind]}: ${trouble.value[i].name}`,
  })),
}));

// How the layer charted was doing
const groupBlocks = computed(() => probedRows.group.value?.blocksOf(day.value));
// the time picked on these charts - while they, as zoomed, show it: else what is told of it would seem to be of what they show
const probedAt = computed(() => {
  const pin = pinned.value;
  const { from, to } = probedRange.value;
  return pin && section_(pin.chart) === 'probed' && pin.t >= from && pin.t <= to
    ? pin.t
    : undefined;
});
const groupValue = computed(() =>
  probedRows.groupValueOf(groupBlocks.value, probedAt.value, isToday.value)
);
const shownDayValue = computed(() =>
  only.value
    ? probedRows.valueOf(only.value, probedAt.value, isToday.value)
    : groupValue.value
);
// the rows shown under theirs
const partRows = computed(() =>
  showsEach.value ? probedRows.rows.value : only.value ? [only.value] : []
);
// How they were doing on each of the last 7 days: all together, and each of those rows, by its key
const weekBlocks = computed(() => {
  const daysOf = (
    x: { blocksOf: (day: DateTime) => IPastBlock[] | undefined } | undefined
  ): IDayBlocks[] =>
    week.value.map((d) => ({
      from: d.toMillis(),
      to: d.plus({ days: 1 }).toMillis(),
      name: d.toLocaleString({
        weekday: 'short',
        month: 'short',
        day: 'numeric',
      }),
      blocks: x?.blocksOf(d),
    }));
  return {
    all: daysOf(probedRows.group.value),
    rows: new Map(partRows.value.map((r) => [r.key, daysOf(r)])),
  };
});
// what they are together
const groupName = computed(() => {
  switch (probedRows.group.value?.layer) {
    case 'base':
      return 'All wired + internet';
    case 'wifi':
      return 'All Wi-Fi';
    default:
      return 'All together';
  }
});
// none for things that are not judged together
const hasStrips = computed(() =>
  (pageUserOptions.value.Week ? week.value : [day.value]).some(
    (d) => probedRows.group.value?.blocksOf(d) !== undefined
  )
);

// Each series' day, summarized
function median_(values: number[]): number | undefined {
  if (values.length === 0) {
    return undefined;
  }
  const sorted = [...values].sort((a, b) => a - b);
  const middle = Math.floor(sorted.length / 2);
  return sorted.length % 2 === 1
    ? sorted[middle]
    : (sorted[middle - 1] + sorted[middle]) / 2;
}
function defined_(values: (number | undefined)[]): number[] {
  return values.filter((v): v is number => v !== undefined);
}
function maxOf_(values: number[]): number | undefined {
  return values.length === 0 ? undefined : Math.max(...values);
}
const probedSummaries = computed(() =>
  [...probed.value, ...dns.value].map((s) => {
    const tried = s.points.reduce((sum, p) => sum + p.tried, 0);
    const answered = s.points.reduce((sum, p) => sum + p.answered, 0);
    const f = (v: number | undefined) => formatValue(s.kind, v);
    return {
      id: s.id,
      name: kDNSKinds.includes(s.kind) ? `DNS: ${s.name}` : s.name,
      detail: s.detail,
      intervals: s.points.length,
      intervalsWithLoss: s.points.filter((p) => p.answered < p.tried).length,
      median: f(median_(defined_(s.points.map((p) => p.average)))),
      worstP95: f(maxOf_(defined_(s.points.map((p) => p.p95)))),
      max: f(maxOf_(defined_(s.points.map((p) => p.max)))),
      jitter: f(median_(defined_(s.points.map((p) => p.jitter)))),
      lossPercent: tried === 0 ? 0 : ((tried - answered) * 100) / tried,
    };
  })
);
const readSummaries = computed(() =>
  [...readFromOS.value]
    .sort((a, b) =>
      a.name !== b.name
        ? a.name.localeCompare(b.name)
        : kKindNames[a.kind].localeCompare(kKindNames[b.kind])
    )
    .map((s) => {
      const averages = defined_(s.points.map((p) => p.average));
      const f = (v: number | undefined) => formatValue(s.kind, v);
      return {
        id: s.id,
        name: s.name,
        detail: s.detail,
        what: kKindNames[s.kind],
        average: f(
          averages.length === 0
            ? undefined
            : averages.reduce((a, b) => a + b, 0) / averages.length
        ),
        max: f(maxOf_(defined_(s.points.map((p) => p.max)))),
        samples: `${s.points.reduce(
          (sum, p) => sum + p.answered,
          0
        )} of ${s.points.reduce((sum, p) => sum + p.tried, 0)}`,
      };
    })
);
</script>

<template>
  <EventBox :networks="shownNetworks" />
  <q-page class="q-pa-md">
    <div class="measurementsColumn">
      <div class="row items-center q-gutter-sm titleRow">
        <div class="text-h5">Measurements</div>
        <q-chip
          v-if="measuredOf"
          removable
          clickable
          :icon="'device' in measuredOf ? 'mdi-devices' : 'mdi-lan'"
          :label="`of ${measuredOfText}`"
          @click="router.push(measuredOfLink ?? '/measurements')"
          @remove="showAll"
          ><q-tooltip>{{
            `Open ${measuredOfText}; remove for every one's measurements`
          }}</q-tooltip></q-chip
        >
        <q-space />
        <q-btn flat round icon="chevron_left" @click="previousDay"
          ><q-tooltip>The day before</q-tooltip></q-btn
        >
        <div class="dayTitle">{{ dayTitle }}</div>
        <q-btn
          flat
          round
          icon="chevron_right"
          :disable="isToday"
          @click="nextDay"
          ><q-tooltip>The day after</q-tooltip></q-btn
        >
        <q-btn
          v-if="!isToday"
          flat
          color="primary"
          label="Today"
          @click="today"
        />
        <q-toggle v-if="isToday" v-model="lastHour" dense label="Last hour"
          ><q-tooltip
            >Each probe and each reading of the last hour, kept in memory by
            WTF</q-tooltip
          ></q-toggle
        >
        <q-btn
          outline
          no-caps
          color="primary"
          label="+ Add event"
          class="text-no-wrap"
          :padding="isNarrow ? '4px 8px' : undefined"
          @click="openEventBox()"
        />
        <q-spinner v-if="loading && !lastHour" size="1.4em" />
      </div>
      <div class="hostLine text-grey-8">
        <HostText
          :text="
            host
              ? 'Measured by the WTF agent on {host}'
              : 'Measured from {host}'
          "
          :host="host"
        />
      </div>
      <q-tabs
        v-model="pageUserOptions.Tab"
        dense
        no-caps
        align="left"
        active-color="primary"
        indicator-color="primary"
        class="pageTabs text-grey-8"
      >
        <q-tab
          v-for="t in kTabs_"
          :key="t.name"
          :name="t.name"
          :label="t.label"
        />
      </q-tabs>
      <q-separator class="pageTabs tabsSeparator" />

      <q-banner v-if="loadError" rounded class="errorBanner">
        <template v-slot:avatar>
          <q-icon name="mdi-alert-outline" color="negative" />
        </template>
        Could not load the measurements: {{ loadError }}
      </q-banner>

      <template v-if="lastHour">
        <MeasurementsCard
          v-for="s in lastHourSections"
          :key="s"
          class="chartCard"
          :of="measuredOf"
          range="1h"
          :section="s"
          :events="shownEvents"
        />
      </template>

      <q-card
        v-if="!lastHour && !loading && !loadError && allSeries.length === 0"
        class="pageCard chartCard"
      >
        <q-card-section class="emptyState">
          <template v-if="measuredOf">
            Nothing measured of {{ measuredOfText }} on this day. WTF probes
            each network's gateways, the devices you watch (on a device's
            Details tab), and the ISP and public hosts through the network
            holding the default route; it times DNS lookups, and reads
            <HostText text="the Wi-Fi and traffic of {host}" :host="host" />.
          </template>
          <template v-else>
            Nothing measured on this day. WTF measures every few minutes; what
            it measures is in Settings.
          </template>
        </q-card-section>
      </q-card>
      <q-card v-if="!lastHour && emptyTabMessage" class="pageCard chartCard">
        <q-card-section class="emptyState">{{
          emptyTabMessage
        }}</q-card-section>
      </q-card>

      <q-card
        v-if="shows_('roundTrip') && probed.length > 0"
        class="pageCard chartCard"
      >
        <q-card-section v-if="!probedRows.ready.value">
          <q-spinner size="1.4em" />
        </q-card-section>
        <template v-else>
          <q-card-section class="row items-center q-gutter-sm q-pb-sm">
            <q-btn-toggle
              v-if="probedRows.groups.value.length > 1"
              :modelValue="probedRows.group.value?.key"
              :options="
                probedRows.groups.value.map((g) => ({
                  label: g.name,
                  value: g.key,
                }))
              "
              no-caps
              unelevated
              color="grey-3"
              text-color="black"
              toggle-color="primary"
              class="text-no-wrap"
              :padding="isNarrow ? '4px 8px' : undefined"
              @update:modelValue="choose_"
            />
            <div
              v-else-if="probedRows.group.value?.layer"
              class="text-subtitle1"
            >
              {{ probedRows.group.value.name }}
            </div>
            <span class="captionIcon"
              ><q-icon name="mdi-information-outline" class="text-grey-7" />
              <q-tooltip max-width="34em"
                >The blocks say how it was doing in each quarter of an hour:
                green is normal, yellow slower than usual there or losing pings,
                red very slow, losing many, or down. The lines are how long each
                thing took to answer a ping (DNS: to look up a made-up name,
                which no cache knows). Click either for the details of that
                time, or a name to see only that one; zoom with the wheel. The
                last 7 days show whether it goes bad at the same time every day.
                The ISP's router answers pings last, so it can read slower than
                the internet past it: watch how it changes, not its
                level.</q-tooltip
              ></span
            >
            <q-btn-toggle
              v-if="hasSeveralLines"
              v-model="pageUserOptions.EachOne"
              :options="[
                { label: 'All together', value: false },
                {
                  label:
                    probedRows.group.value?.layer === 'base'
                      ? 'Each part'
                      : 'Each device',
                  value: true,
                },
              ]"
              no-caps
              unelevated
              color="grey-3"
              text-color="black"
              toggle-color="primary"
              class="text-no-wrap q-mr-sm"
              :padding="isNarrow ? '4px 8px' : undefined"
            />
            <q-btn-toggle
              v-if="hasStrips"
              v-model="pageUserOptions.Week"
              :options="[
                { label: isToday ? 'Today' : 'This day', value: false },
                { label: 'Last 7 days', value: true },
              ]"
              no-caps
              unelevated
              color="grey-3"
              text-color="black"
              toggle-color="primary"
              class="text-no-wrap"
              :padding="isNarrow ? '4px 8px' : undefined"
            />
            <q-space />
            <q-btn-toggle
              v-model="pageUserOptions.Statistic"
              :options="kStatistics_"
              dense
              no-caps
              unelevated
              toggle-color="primary"
              class="statisticToggle"
            />
          </q-card-section>
          <q-card-section class="q-pt-none">
            <StripLine
              v-if="showsEach || (!showsWeek && (hasSeveralLines || hasStrips))"
              :blocks="groupBlocks"
              :range="probedRange"
              :plot="probedGrid"
              :isNarrow="isNarrow"
              :at="probedAt"
              :events="events"
              @pick="(t: number) => pin_('rtt', t)"
            >
              <template v-if="hasSeveralLines">{{ groupName }}</template>
              <template v-if="showsWeek" #strip>
                <HealthDays
                  :days="weekBlocks.all"
                  isNamed
                  :zoom="probedZoom"
                  :events="events"
                  @pick="(d, t) => pickOn_(d.from, t)"
                />
              </template>
              <template #value>
                <span :class="textColor(groupValue?.status)">{{
                  groupValue?.text
                }}</span>
              </template>
            </StripLine>
            <StripLine
              v-for="r in partRows"
              :key="r.key"
              :blocks="showsWeek ? undefined : r.blocks"
              :range="probedRange"
              :plot="probedGrid"
              :isNarrow="isNarrow"
              :at="showsWeek && !showsEach ? undefined : probedAt"
              :events="events"
              :class="{ notChosen: only && r.key !== only.key }"
              @pick="(t: number) => pin_('rtt', t)"
            >
              <div
                class="row no-wrap items-center"
                :style="{
                  paddingLeft:
                    showsWeek && !showsEach ? '0' : `${(r.depth + 1) * 18}px`,
                }"
              >
                <span
                  class="lineKey"
                  :style="{ borderTop: `3px ${r.dash} ${r.color}` }"
                />
                <span
                  class="ellipsis choosable"
                  :class="{ 'text-weight-bold': r.key === only?.key }"
                  role="button"
                  tabindex="0"
                  @click="toggleOnly_(r.key)"
                  @keydown.enter="toggleOnly_(r.key)"
                  >{{ named_(r.name)
                  }}<q-tooltip max-width="26em"
                    >{{ r.title }}. Click to see
                    {{
                      r.key === only?.key ? 'all of them again' : 'only this'
                    }}.</q-tooltip
                  ></span
                >
                <q-btn
                  v-if="r.key === only?.key"
                  flat
                  round
                  dense
                  size="xs"
                  icon="mdi-close"
                  aria-label="All of them again"
                  @click="onlyKey = undefined"
                  ><q-tooltip>All of them again</q-tooltip></q-btn
                >
                <q-btn
                  v-if="r.parts.length > 0 && showsEach"
                  flat
                  round
                  dense
                  size="xs"
                  :icon="
                    probedRows.opened.has(r.key)
                      ? 'mdi-chevron-up'
                      : 'mdi-chevron-down'
                  "
                  :aria-label="`Each of the ${r.parts.length}`"
                  @click="probedRows.open(r)"
                  ><q-tooltip>{{
                    `Each of the ${r.parts.length}, dashed in the chart`
                  }}</q-tooltip></q-btn
                >
              </div>
              <template v-if="showsWeek && showsEach && r.blocks" #strip>
                <HealthDays
                  :days="weekBlocks.rows.get(r.key) ?? []"
                  :zoom="probedZoom"
                  :events="events"
                  @pick="(d, t) => pickOn_(d.from, t)"
                />
              </template>
              <template v-if="showsEach || !showsWeek" #value>
                <span
                  v-for="v in [probedRows.valueOf(r, probedAt, isToday)]"
                  :key="v.text"
                  :class="textColor(v.status)"
                  >{{ v.text
                  }}<q-tooltip v-if="v.title" max-width="30em">{{
                    v.title
                  }}</q-tooltip></span
                >
              </template>
            </StripLine>
            <div v-if="showsEach" class="chooseHint">
              {{
                only
                  ? 'Click it again to see all of them'
                  : 'Click a name to see only that one'
              }}
            </div>
            <template v-if="showsWeek && !showsEach">
              <StripLine
                v-for="d in (only && weekBlocks.rows.get(only.key)) ??
                weekBlocks.all"
                :key="d.from"
                :blocks="d.blocks"
                :range="zoomedTo(d, probedZoom)"
                :plot="probedGrid"
                :isNarrow="isNarrow"
                :at="d.from === day.toMillis() ? probedAt : undefined"
                :events="events"
                @pick="(t: number) => pickOn_(d.from, t)"
              >
                <span
                  class="dayName"
                  :class="{ 'text-weight-bold': d.from === day.toMillis() }"
                  :style="{ paddingLeft: only ? '24px' : '0' }"
                  @click="showDay_(d.from)"
                  >{{ d.name }}</span
                >
                <template #value>
                  <span
                    v-if="d.from === day.toMillis()"
                    :class="textColor(shownDayValue?.status)"
                    >{{ shownDayValue?.text }}</span
                  >
                </template>
              </StripLine>
            </template>
            <div class="roundTripChart">
              <EChart
                :option="roundTripOption"
                group="measurements"
                @pick="(x: number) => pin_('rtt', x)"
                @legend="pickName_"
                :events="events"
                @zoom="(start, end) => (probedZoom = { start, end })"
              />
            </div>

            <MeasurementsDetails
              v-if="details && probedAt !== undefined"
              :title="`The time you clicked: ${details.title}`"
              :columns="details.columns"
              :rows="details.rows"
              @close="pinned = undefined"
            />
          </q-card-section>
        </template>
      </q-card>

      <q-card v-if="shows_('dns') && dns.length > 0" class="pageCard chartCard">
        <q-card-section class="row items-center q-pb-none">
          <div class="text-h6">DNS lookups</div>
          <q-space />
          <q-btn-toggle
            v-model="pageUserOptions.Statistic"
            :options="kStatistics_"
            dense
            no-caps
            unelevated
            toggle-color="primary"
            class="statisticToggle"
          />
        </q-card-section>
        <q-card-section class="caption q-pt-xs">
          How long <HostText text="{host}'s lookups" :host="host" /> took: a few
          of each kind with each burst of probes, as their
          {{ kStatistics_.find((s) => s.value === statistic)?.label }}. New
          names are made up, so no cache knows them: the DNS server must ask
          others, as when a site is opened for the first time. Popular names are
          often in the cache of <HostText text="{host}" :host="host" />, or of
          the DNS server. If only new names are slow, the trouble is past the
          DNS server; if both are, it is the server, or the way to it. A red
          mark: failed lookups. Click a time for the details.
        </q-card-section>
        <q-card-section class="q-pt-none">
          <div class="roundTripChart">
            <EChart
              :option="dnsOption"
              :events="shownEvents"
              group="measurements"
              @pick="(x: number) => pin_('dns', x)"
              @legend="(shown) => (dnsLegend = shown)"
            />
          </div>
          <MeasurementsDetails
            v-if="details?.chart === 'dns'"
            :title="details.title"
            :columns="details.columns"
            :rows="details.rows"
            @close="pinned = undefined"
          />
        </q-card-section>
      </q-card>

      <q-card
        v-if="shows_('wifi') && wifiSignal.length > 0"
        class="pageCard chartCard"
      >
        <q-card-section class="q-pb-none">
          <div class="text-h6">Wi-Fi</div>
        </q-card-section>
        <q-card-section class="caption q-pt-xs">
          <HostText text="{host}'s Wi-Fi" :host="host" />, read from its OS:
          each interval's average. Signal quality: 0% is -100 dBm, 100% is -50
          dBm. A new access point is a new line. Click a time for the details.
        </q-card-section>
        <q-card-section class="q-pt-none">
          <div class="smallChart">
            <EChart
              :option="wifiSignalOption"
              :events="shownEvents"
              group="measurements"
              @pick="(x: number) => pin_('signal', x)"
            />
          </div>
          <MeasurementsDetails
            v-if="details?.chart === 'signal'"
            :title="details.title"
            :columns="details.columns"
            :rows="details.rows"
            @close="pinned = undefined"
          />
        </q-card-section>
        <q-card-section v-if="wifiRates.length > 0" class="caption q-py-none">
          Link rates: receive solid, transmit dashed.
        </q-card-section>
        <q-card-section v-if="wifiRates.length > 0" class="q-pt-none">
          <div class="smallChart">
            <EChart
              :option="wifiRatesOption"
              :events="shownEvents"
              group="measurements"
              @pick="(x: number) => pin_('rate', x)"
            />
          </div>
          <MeasurementsDetails
            v-if="details?.chart === 'rate'"
            :title="details.title"
            :columns="details.columns"
            :rows="details.rows"
            @close="pinned = undefined"
          />
        </q-card-section>
      </q-card>

      <q-card
        v-if="shows_('traffic') && (traffic.length > 0 || hasTroubleSeries)"
        class="pageCard chartCard"
      >
        <q-card-section class="q-pb-none">
          <div class="text-h6">Traffic</div>
        </q-card-section>
        <template v-if="traffic.length > 0">
          <q-card-section class="caption q-pt-xs">
            <HostText text="{host}'s traffic" :host="host" /> through each
            network with a gateway, read from its OS: each interval's average -
            received above the axis, sent below. Click a time for the details.
          </q-card-section>
          <q-card-section class="q-pt-none">
            <div class="trafficChart">
              <EChart
                :option="trafficOption"
                :events="shownEvents"
                group="measurements"
                @pick="(x: number) => pin_('traffic', x)"
              />
            </div>
            <MeasurementsDetails
              v-if="details?.chart === 'traffic'"
              :title="details.title"
              :columns="details.columns"
              :rows="details.rows"
              @close="pinned = undefined"
            />
          </q-card-section>
        </template>
        <q-card-section v-if="trouble.length > 0" class="caption q-py-none">
          Errors, drops and TCP retransmits, per second: each interval's
          average.
          <!-- until Stroika #1384 counts lost packets apart from ignored ones (WTF #114) -->
          <template v-if="trouble.some((s) => s.kind === 'Packets-Dropped')">
            On Linux, drops include broadcasts the machine has no use for: a
            steady one or so a second is usually harmless.
          </template>
        </q-card-section>
        <q-card-section v-if="trouble.length > 0" class="q-pt-none">
          <div :style="{ height: `${troublePlotTop + 180}px` }">
            <EChart
              :option="troubleOption"
              :events="shownEvents"
              group="measurements"
              @pick="(x: number) => pin_('trouble', x)"
            />
          </div>
          <MeasurementsDetails
            v-if="details?.chart === 'trouble'"
            :title="details.title"
            :columns="details.columns"
            :rows="details.rows"
            @close="pinned = undefined"
          />
        </q-card-section>
        <q-card-section v-else-if="hasTroubleSeries" class="caption">
          No errors, drops or TCP retransmits on this day.
        </q-card-section>
      </q-card>

      <q-card
        v-if="shows_('bySeries') && allSeries.length > 0"
        class="pageCard chartCard"
      >
        <q-card-section class="q-pb-none">
          <div class="text-h6">The day, by series</div>
        </q-card-section>
        <q-card-section v-if="probedSummaries.length > 0">
          <q-markup-table flat dense separator="horizontal">
            <thead>
              <tr>
                <th class="text-left">Probed</th>
                <th class="text-right">Intervals</th>
                <th class="text-right">Median</th>
                <th class="text-right">Worst p95</th>
                <th class="text-right">Max</th>
                <th class="text-right">Jitter</th>
                <th class="text-right">Loss</th>
              </tr>
            </thead>
            <tbody>
              <tr v-for="s in probedSummaries" :key="s.id">
                <td class="text-left">
                  <div>{{ s.name }}</div>
                  <div class="caption">{{ s.detail }}</div>
                </td>
                <td class="text-right">{{ s.intervals }}</td>
                <td class="text-right">{{ s.median }}</td>
                <td class="text-right">{{ s.worstP95 }}</td>
                <td class="text-right">{{ s.max }}</td>
                <td class="text-right">{{ s.jitter }}</td>
                <td class="text-right">
                  {{ s.lossPercent.toFixed(2) }}%
                  <div class="caption">
                    in {{ s.intervalsWithLoss }} of {{ s.intervals }}
                  </div>
                </td>
              </tr>
            </tbody>
          </q-markup-table>
          <div class="caption q-mt-sm">
            Median: of the intervals' averages. Jitter: the median of the
            intervals' jitter - the average change between successive round-trip
            times.
          </div>
        </q-card-section>
        <q-card-section v-if="readSummaries.length > 0">
          <q-markup-table flat dense separator="horizontal">
            <thead>
              <tr>
                <th class="text-left">Read from the OS</th>
                <th class="text-left">What</th>
                <th class="text-right">Average</th>
                <th class="text-right">Max</th>
                <th class="text-right">Samples</th>
              </tr>
            </thead>
            <tbody>
              <tr v-for="s in readSummaries" :key="s.id">
                <td class="text-left">
                  <div>{{ s.name }}</div>
                  <div class="caption">{{ s.detail }}</div>
                </td>
                <td class="text-left">{{ s.what }}</td>
                <td class="text-right">{{ s.average }}</td>
                <td class="text-right">{{ s.max }}</td>
                <td class="text-right">{{ s.samples }}</td>
              </tr>
            </tbody>
          </q-markup-table>
          <div class="caption q-mt-sm">
            Average: of the intervals' averages. Max: the highest sample - a
            spike the averages hide. Samples: read, of those tried.
          </div>
        </q-card-section>
      </q-card>
    </div>
  </q-page>
</template>

<style lang="scss" scoped>
.measurementsColumn {
  display: flex;
  flex-direction: column;
  align-items: center;
}

.titleRow,
.hostLine,
.pageTabs,
.errorBanner,
.chartCard {
  width: 100%;
  max-width: 1400px;
}

.tabsSeparator {
  margin-bottom: 1.2em;
}

.titleRow {
  margin-bottom: 0.2em;
}

.hostLine {
  margin-bottom: 0.6em;
}

.dayTitle {
  font-size: 1.05rem;
  min-width: 15em;
  text-align: center;
}

.errorBanner {
  background-color: $red-1;
  border: 1px solid $red-3;
  margin-bottom: 1.2em;
}

.chartCard {
  margin-bottom: 1.2em;
}

.text-h6 {
  font-size: 1.15rem;
  line-height: 1.6rem;
}

.caption {
  color: $grey-7;
  font-size: 0.85rem;
}

/* beside a heading: smaller than it */
.captionIcon {
  font-size: 1rem;
}

/* its line, as in the chart */
.lineKey {
  flex: none;
  width: 18px;
  margin-right: 6px;
}
.dayName {
  cursor: pointer;
}
/* a name: click it to see only that one */
.choosable {
  cursor: pointer;
}
.choosable:hover {
  color: $primary;
  text-decoration: underline;
}
.notChosen {
  opacity: 0.35;
}
.chooseHint {
  padding-left: 42px;
  color: $grey-7;
  font-size: 12px;
}

.roundTripChart {
  height: 380px;
}

.trafficChart {
  height: 300px;
}

.smallChart {
  height: 220px;
}

.emptyState {
  color: $grey-8;
}

.statisticToggle {
  border: 1px solid $grey-4;
}
</style>
