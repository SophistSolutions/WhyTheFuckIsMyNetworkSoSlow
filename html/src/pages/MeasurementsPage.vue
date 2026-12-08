<script setup lang="ts">
/**
 *  The Measurements page: one local day's measurements (GET /api/v1/measurements?day= - its days are UTC, so the two the
 *  local day overlaps are read), as charts - the probed series' round-trip times (a statistic of each interval's burst)
 *  and loss; then what is read from this host's OS, its Wi-Fi and traffic - and a summary of each series. Today's
 *  refreshes every minute.
 */
import { DateTime } from 'luxon';
import { computed, onMounted, onUnmounted, ref, watch } from 'vue';

import EChart from 'components/EChart.vue';
import MeasurementsDetails from 'components/MeasurementsDetails.vue';
import { IMeasurementDay, MeasurementKind } from 'src/models/IMeasurements';
import { fetchMeasurements, fetchNetworkInterfaces } from 'src/proxy/API';
import { kPublicHostOperators } from 'src/utils/PublicHosts';
import { useViewOptions } from 'src/utils/ViewOptions';

type Statistic_ = 'average' | 'p95' | 'min' | 'max';
const kStatistics_: { label: string; value: Statistic_ }[] = [
  { label: 'Average', value: 'average' },
  { label: 'p95', value: 'p95' },
  { label: 'Min', value: 'min' },
  { label: 'Max', value: 'max' },
];

// The kinds charted together, in the order listed
const kProbedKinds_: MeasurementKind[] = ['Gateway', 'ISP', 'Internet'];
const kTrafficKinds_: MeasurementKind[] = ['Bytes-Received', 'Bytes-Sent'];
const kTroubleKinds_: MeasurementKind[] = [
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

const kRefreshInterval_ = 60 * 1000;

// One interval of one series, in the series' unit
interface IPoint_ {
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

// One series: the intervals of its day documents in the day shown, in time order
interface ISeries_ {
  id: string; // for the charts and tables
  kind: MeasurementKind;
  name: string;
  detail: string;
  interfaceName?: string;
  onGatewayNetwork: boolean; // on a network with a gateway: so not one inside this host (docker's, say)
  points: IPoint_[];
}

// The page's tabs - one per section, and All for every section at once
type Tab_ = 'roundTrip' | 'wifi' | 'traffic' | 'bySeries' | 'all';
const kTabs_: { name: Tab_; label: string }[] = [
  { name: 'roundTrip', label: 'Round-trip time and loss' },
  { name: 'wifi', label: 'Wi-Fi' },
  { name: 'traffic', label: 'Traffic' },
  { name: 'bySeries', label: 'By series' },
  { name: 'all', label: 'All' },
];

const day = ref(DateTime.local().startOf('day'));
// The tab and the statistic last shown - kept in this browser (the day shown starts at today)
const pageUserOptions = useViewOptions('Measurements-Page-User-Options', {
  Tab: 'roundTrip' as Tab_,
  Statistic: 'average' as Statistic_,
});
// one stored that is no longer a choice ('averageMS', before WTF 1.0d22) is the default
if (!kTabs_.some((t) => t.name === pageUserOptions.value.Tab)) {
  pageUserOptions.value.Tab = 'roundTrip';
}
if (!kStatistics_.some((s) => s.value === pageUserOptions.value.Statistic)) {
  pageUserOptions.value.Statistic = 'average';
}
function shows_(tab: Tab_): boolean {
  return (
    pageUserOptions.value.Tab === tab || pageUserOptions.value.Tab === 'all'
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

async function load() {
  const utcDays = new Set<string>();
  for (const t of [day.value, dayEnd.value.minus({ milliseconds: 1 })]) {
    const d = t.toUTC().toISODate();
    if (d !== null) {
      utcDays.add(d);
    }
  }
  loading.value = true;
  try {
    const results = await Promise.all(
      [...utcDays].map((d) => fetchMeasurements(d))
    );
    documents.value = results.flat();
    loadError.value = undefined;
  } catch (e) {
    loadError.value = e instanceof Error ? e.message : String(e);
  } finally {
    loading.value = false;
  }
}

// the interfaces' names, for the series read from them: without, their IDs are shown
async function loadInterfaceNames() {
  try {
    const names = new Map<string, string>();
    for (const i of await fetchNetworkInterfaces()) {
      names.set(i.platformInterfaceID.toLowerCase(), i.friendlyName);
    }
    interfaceNames.value = names;
  } catch {
    // shown by ID
  }
}

function previousDay() {
  day.value = day.value.minus({ days: 1 });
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
  void loadInterfaceNames();
  refreshTimer = setInterval(() => {
    if (isToday.value) {
      void load();
    }
  }, kRefreshInterval_);
});
onUnmounted(() => clearInterval(refreshTimer));
watch(day, () => {
  documents.value = [];
  void load();
});

function seriesLabel_(
  d: IMeasurementDay
): Pick<ISeries_, 'name' | 'detail' | 'interfaceName'> {
  const s = d.series;
  const network = (s.networkAddresses ?? []).join(', ');
  const interfaceID = s.interfaces?.[0];
  const interfaceName =
    interfaceID === undefined
      ? undefined
      : interfaceNames.value.get(interfaceID.toLowerCase()) ?? interfaceID;
  switch (s.kind) {
    case 'Gateway':
      return { name: `Gateway ${s.target ?? ''}`, detail: network };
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
      return { name: 'This host', detail: 'all its TCP connections' };
    default:
      return { name: interfaceName ?? '?', detail: network, interfaceName };
  }
}

function valueAt_(column: (number | null)[] | undefined, i: number) {
  return column?.[i] ?? undefined;
}

// What is drawn as one line: what a stored series is, but a probed one by its network's addresses and gateways, not
// the interfaces it was seen through - so an interface joining that network (Wi-Fi beside Ethernet) does not start a new
// line, as it starts a new stored series
function chartKey_(d: IMeasurementDay): string {
  const s = d.series;
  const set = (values?: string[]) => [...(values ?? [])].sort().join(',');
  return [
    s.kind,
    s.target ?? '',
    s.targetHardwareAddress ?? '',
    s.ssid ?? '',
    set(s.networkAddresses),
    set(s.gateways),
    kProbedKinds_.includes(s.kind) ? '' : set(s.interfaces),
  ].join('|');
}

const allSeries = computed((): ISeries_[] => {
  const start = day.value.toMillis();
  const end = dayEnd.value.toMillis();
  const byKey = new Map<string, ISeries_>();
  for (const d of documents.value) {
    const key = chartKey_(d);
    const s: ISeries_ = byKey.get(key) ?? {
      id: `s${byKey.size}`,
      kind: d.series.kind,
      ...seriesLabel_(d),
      onGatewayNetwork: (d.series.gateways ?? []).length > 0,
      points: [],
    };
    byKey.set(key, s);
    const dayStart = DateTime.fromISO(d.day, { zone: 'utc' }).toMillis();
    (d.tried ?? []).forEach((tried, i) => {
      const t = dayStart + i * d.intervalSeconds * 1000;
      if (tried === null || t < start || t >= end) {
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
});
const seriesById = computed(
  () => new Map(allSeries.value.map((s) => [s.id, s]))
);

// the series of kinds, in kinds' order, then by name
function seriesOf_(kinds: MeasurementKind[]): ISeries_[] {
  return allSeries.value
    .filter((s) => kinds.includes(s.kind))
    .sort((a, b) =>
      a.kind !== b.kind
        ? kinds.indexOf(a.kind) - kinds.indexOf(b.kind)
        : a.name.localeCompare(b.name)
    );
}
const probed = computed(() => seriesOf_(kProbedKinds_));
const wifiSignal = computed(() => seriesOf_(['WiFi-Signal-Quality']));
const wifiRates = computed(() =>
  seriesOf_(['WiFi-Receive-Rate', 'WiFi-Transmit-Rate'])
);
// traffic through networks with a gateway; one inside this host (docker's) is in the table only
const traffic = computed(() =>
  seriesOf_(kTrafficKinds_).filter((s) => s.onGatewayNetwork)
);
// errors, drops and retransmits - those with any
const trouble = computed(() =>
  seriesOf_(kTroubleKinds_).filter((s) =>
    s.points.some((p) => (p.max ?? 0) > 0)
  )
);
const readFromOS = computed(() =>
  allSeries.value.filter((s) => !kProbedKinds_.includes(s.kind))
);
const hasTroubleSeries = computed(() =>
  allSeries.value.some((s) => kTroubleKinds_.includes(s.kind))
);

// why the tab shown has nothing, on a day with measurements (one with none says so for every tab)
const emptyTabMessage = computed((): string | undefined => {
  if (loading.value || allSeries.value.length === 0) {
    return undefined;
  }
  switch (pageUserOptions.value.Tab) {
    case 'roundTrip':
      return probed.value.length > 0
        ? undefined
        : 'Nothing probed on this day. On Linux and macOS, probing needs WTF running as root; what is probed is in Settings.';
    case 'wifi':
      return wifiSignal.value.length > 0
        ? undefined
        : "No Wi-Fi read on this day: WTF reads a connected Wi-Fi interface's signal quality and link rates - on Windows only, for now.";
    case 'traffic':
      return traffic.value.length > 0 || hasTroubleSeries.value
        ? undefined
        : 'No traffic read on this day: WTF reads it on Windows and Linux, unless Traffic is off in Settings.';
    default:
      return undefined;
  }
});

function color_(i: number): string {
  return kSeriesColors_[i] ?? kOtherColor_;
}
function colored_(i: number) {
  const c = color_(i);
  return { itemStyle: { color: c }, lineStyle: { color: c, width: 2 } };
}

function lossPercent_(p: IPoint_): number {
  return p.tried === 0 ? 0 : ((p.tried - p.answered) * 100) / p.tried;
}

// a line's [time, value] pairs, broken (a null) where intervals are missing - WTF not running, say
function lineData_(
  s: ISeries_,
  value: (p: IPoint_) => number | undefined
): [number, number | null][] {
  const result: [number, number | null][] = [];
  let previous: IPoint_ | undefined;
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

// A value of kind, in the unit it is charted and shown in
function chartValue_(kind: MeasurementKind, v: number): number {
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
function format_(kind: MeasurementKind, v: number | undefined): string {
  if (v === undefined) {
    return '-';
  }
  const c = chartValue_(kind, v);
  switch (kind) {
    case 'Gateway':
    case 'ISP':
    case 'Internet':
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
const kKindNames_: Record<MeasurementKind, string> = {
  Gateway: 'Round-trip time',
  ISP: 'Round-trip time',
  Internet: 'Round-trip time',
  'WiFi-Signal-Quality': 'Wi-Fi signal quality',
  'WiFi-Receive-Rate': 'Wi-Fi receive rate',
  'WiFi-Transmit-Rate': 'Wi-Fi transmit rate',
  'Bytes-Received': 'Received',
  'Bytes-Sent': 'Sent',
  Errors: 'Errors',
  'Packets-Dropped': 'Packets dropped',
  'TCP-Retransmits': 'TCP retransmits',
};

function escapeHTML_(s: string): string {
  return s.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');
}

// The charts, each with its series' IDs suffixed by its name; those of one section share a time picked
type Chart_ = 'rtt' | 'loss' | 'signal' | 'rate' | 'traffic' | 'trouble';
type Section_ = 'probed' | 'wifi' | 'traffic';
function section_(chart: Chart_): Section_ {
  switch (chart) {
    case 'rtt':
    case 'loss':
      return 'probed';
    case 'signal':
    case 'rate':
      return 'wifi';
    default:
      return 'traffic';
  }
}
function seriesOfSection_(section: Section_): ISeries_[] {
  switch (section) {
    case 'probed':
      return probed.value;
    case 'wifi':
      return [...wifiSignal.value, ...wifiRates.value];
    default:
      return [...traffic.value, ...trouble.value];
  }
}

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
function shortName_(s: ISeries_): string {
  const k = kShortNames_[s.kind];
  return k === undefined ? s.name : `${s.name} ${k}`;
}

// a point's value as chart draws it, as text
function chartValueText_(chart: Chart_, s: ISeries_, p: IPoint_): string {
  switch (chart) {
    case 'rtt':
      return format_(s.kind, p[statistic.value]);
    case 'loss':
      return `${Math.round(lossPercent_(p))}%`;
    default:
      return format_(s.kind, p.average);
  }
}

// The hover readout: compact - each series' value, then its name - with the details a click away
interface ITooltipParam_ {
  seriesId: string;
  color: string;
  value: [number, number | null];
}
function tooltip_(params: unknown): string {
  const list = params as ITooltipParam_[];
  if (list.length === 0) {
    return '';
  }
  const time = DateTime.fromMillis(list[0].value[0]).toLocaleString(
    DateTime.TIME_SIMPLE
  );
  const lines = [
    `<div style="color: #757575; font-size: 11px">${time} - click for details</div>`,
  ];
  for (const param of list) {
    const [id, chart] = param.seriesId.split('-') as [string, Chart_];
    const s = seriesById.value.get(id);
    const p = s?.points.find((x) => x.t === param.value[0]);
    if (s !== undefined && p !== undefined) {
      // a line key, as the lines are drawn
      const key = `<span style="display: inline-block; width: 12px; height: 2px; margin: 0 6px 3px 0; background: ${param.color}"></span>`;
      lines.push(
        `<div>${key}<b>${escapeHTML_(
          chartValueText_(chart, s, p)
        )}</b> ${escapeHTML_(shortName_(s))}</div>`
      );
    }
  }
  return lines.join('');
}
// in the plot's top corner away from the pointer - not following it, so it covers nothing being pointed at
function tooltipPosition_(
  point: number[],
  _params: unknown,
  _dom: unknown,
  _rect: unknown,
  size: { contentSize: number[]; viewSize: number[] }
): number[] {
  const y = kGrid_.top + 4;
  return point[0] > size.viewSize[0] / 2
    ? [kGrid_.left + 8, y]
    : [size.viewSize[0] - size.contentSize[0] - kGrid_.right - 8, y];
}

const kGrid_ = { left: 64, right: 24, top: 40, bottom: 28 };
const commonOption = computed(() => ({
  animation: false,
  tooltip: {
    trigger: 'axis',
    formatter: tooltip_,
    position: tooltipPosition_,
    transitionDuration: 0,
    backgroundColor: 'rgba(255, 255, 255, 0.9)',
    borderColor: '#e0e0e0',
    borderWidth: 1,
    padding: [4, 8],
    textStyle: { fontSize: 12, color: '#424242' },
    extraCssText: 'box-shadow: none; line-height: 1.5;',
  },
  legend: { top: 0, type: 'scroll' },
  xAxis: {
    type: 'time',
    min: day.value.toMillis(),
    max: dayEnd.value.toMillis(),
  },
  dataZoom: [{ type: 'inside', filterMode: 'none' }],
}));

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
// given to the first series of each chart - with no line when nothing is picked on its section, so the line goes
function pinMark_(chart: Chart_) {
  const pin = pinned.value;
  const marked = pin !== undefined && section_(pin.chart) === section_(chart);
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
  const rows = seriesOfSection_(section).flatMap((s) => {
    const p = s.points.find((x) => x.t === pin.t);
    if (p === undefined) {
      return [];
    }
    const f = (v: number | undefined) => format_(s.kind, v);
    const cells =
      section === 'probed'
        ? [
            f(p.average),
            f(p.min),
            f(p.p95),
            f(p.max),
            f(p.jitter),
            `${Math.round(lossPercent_(p))}% (${p.answered} of ${p.tried})`,
          ]
        : [f(p.average), f(p.min), f(p.max), `${p.answered} of ${p.tried}`];
    return [
      {
        id: s.id,
        name:
          section === 'probed' ? s.name : `${s.name}: ${kKindNames_[s.kind]}`,
        detail: s.detail,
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
        : ['Read from the OS', 'Average', 'Min', 'Max', 'Samples'],
    rows,
  };
});

// markers only while a line has too few points to be drawn: one between gaps draws nothing
function showSymbol_(s: ISeries_): boolean {
  return s.points.length <= 3;
}

// chart's line per series, of its average (or as given), in its charted unit
function lines_(
  chart: Chart_,
  list: ISeries_[],
  value?: (p: IPoint_) => number | undefined
) {
  return list.map((s, i) => ({
    id: `${s.id}-${chart}`,
    name: s.name,
    type: 'line',
    showSymbol: showSymbol_(s),
    connectNulls: false,
    ...colored_(i),
    ...(i === 0 ? pinMark_(chart) : {}),
    data: lineData_(s, (p) => {
      const v = value ? value(p) : p.average;
      return v === undefined ? undefined : chartValue_(s.kind, v);
    }),
  }));
}

const roundTripOption = computed(() => ({
  ...commonOption.value,
  grid: kGrid_,
  yAxis: { type: 'value', name: 'ms', min: 0 },
  series: lines_('rtt', probed.value, (p) => p[statistic.value]),
}));

const lossOption = computed(() => ({
  ...commonOption.value,
  grid: { ...kGrid_, bottom: 64 },
  yAxis: {
    type: 'value',
    name: 'loss %',
    min: 0,
    // at least 0-10%, so a lost probe does not fill the chart
    max: (extent: { max: number }) =>
      Math.max(10, Math.ceil(extent.max / 10) * 10),
  },
  dataZoom: [
    { type: 'inside', filterMode: 'none' },
    { type: 'slider', filterMode: 'none', bottom: 8 },
  ],
  series: probed.value.map((s, i) => ({
    id: `${s.id}-loss`,
    name: s.name,
    type: 'line',
    step: 'start',
    showSymbol: showSymbol_(s),
    connectNulls: false,
    ...colored_(i),
    ...(i === 0 ? pinMark_('loss') : {}),
    areaStyle: { color: color_(i), opacity: 0.12 },
    data: lineData_(s, lossPercent_),
  })),
}));

const wifiSignalOption = computed(() => ({
  ...commonOption.value,
  grid: kGrid_,
  yAxis: { type: 'value', name: '%', min: 0, max: 100 },
  series: lines_('signal', wifiSignal.value),
}));

// receive solid, transmit dashed, one color per Wi-Fi network
const wifiRatesOption = computed(() => {
  const names = [...new Set(wifiRates.value.map((s) => s.name))];
  return {
    ...commonOption.value,
    grid: kGrid_,
    yAxis: { type: 'value', name: 'Mbit/s', min: 0 },
    series: wifiRates.value.map((s, i) => {
      const c = color_(names.indexOf(s.name));
      return {
        id: `${s.id}-rate`,
        name: s.name,
        type: 'line',
        showSymbol: showSymbol_(s),
        connectNulls: false,
        itemStyle: { color: c },
        lineStyle: {
          color: c,
          width: 2,
          type: s.kind === 'WiFi-Transmit-Rate' ? 'dashed' : 'solid',
        },
        ...(i === 0 ? pinMark_('rate') : {}),
        data: lineData_(s, (p) =>
          p.average === undefined ? undefined : chartValue_(s.kind, p.average)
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
    grid: kGrid_,
    yAxis: {
      type: 'value',
      name: 'Mbit/s',
      axisLabel: { formatter: (v: number) => `${Math.abs(v)}` },
    },
    series: traffic.value.map((s, i) => {
      const c = color_(names.indexOf(s.name));
      const sign = s.kind === 'Bytes-Sent' ? -1 : 1;
      return {
        id: `${s.id}-traffic`,
        name: s.name,
        type: 'line',
        showSymbol: showSymbol_(s),
        connectNulls: false,
        itemStyle: { color: c },
        lineStyle: { color: c, width: 2 },
        areaStyle: { color: c, opacity: 0.12 },
        ...(i === 0 ? pinMark_('traffic') : {}),
        data: lineData_(s, (p) =>
          p.average === undefined
            ? undefined
            : sign * chartValue_(s.kind, p.average)
        ),
      };
    }),
  };
});

const troubleOption = computed(() => ({
  ...commonOption.value,
  grid: kGrid_,
  yAxis: { type: 'value', name: 'per second', min: 0 },
  series: lines_('trouble', trouble.value).map((line, i) => ({
    ...line,
    name: `${trouble.value[i].name}: ${kKindNames_[trouble.value[i].kind]}`,
  })),
}));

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
  probed.value.map((s) => {
    const tried = s.points.reduce((sum, p) => sum + p.tried, 0);
    const answered = s.points.reduce((sum, p) => sum + p.answered, 0);
    const f = (v: number | undefined) => format_(s.kind, v);
    return {
      id: s.id,
      name: s.name,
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
        : kKindNames_[a.kind].localeCompare(kKindNames_[b.kind])
    )
    .map((s) => {
      const averages = defined_(s.points.map((p) => p.average));
      const f = (v: number | undefined) => format_(s.kind, v);
      return {
        id: s.id,
        name: s.name,
        detail: s.detail,
        what: kKindNames_[s.kind],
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
  <q-page class="q-pa-md">
    <div class="measurementsColumn">
      <div class="row items-center q-gutter-sm titleRow">
        <div class="text-h5">Measurements</div>
        <q-space />
        <q-btn
          flat
          round
          icon="chevron_left"
          title="The day before"
          @click="previousDay"
        />
        <div class="dayTitle">{{ dayTitle }}</div>
        <q-btn
          flat
          round
          icon="chevron_right"
          title="The day after"
          :disable="isToday"
          @click="nextDay"
        />
        <q-btn
          v-if="!isToday"
          flat
          color="primary"
          label="Today"
          @click="today"
        />
        <q-spinner v-if="loading" size="1.4em" />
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

      <q-card
        v-if="!loading && !loadError && allSeries.length === 0"
        class="pageCard chartCard"
      >
        <q-card-section class="emptyState">
          Nothing measured on this day. WTF measures every few minutes (see
          Settings); on Linux and macOS, probing needs WTF running as root.
        </q-card-section>
      </q-card>
      <q-card v-if="emptyTabMessage" class="pageCard chartCard">
        <q-card-section class="emptyState">{{
          emptyTabMessage
        }}</q-card-section>
      </q-card>

      <template v-if="shows_('roundTrip') && probed.length > 0">
        <q-card class="pageCard chartCard">
          <q-card-section class="row items-center q-pb-none">
            <div class="text-h6">Round-trip time</div>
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
            Each interval's burst of probes, as its
            {{ kStatistics_.find((s) => s.value === statistic)?.label }}.
            Gateways show this host's network; the ISP's router, the line to the
            ISP too; the public hosts, everything to them. A router answers such
            probes slowly, so the ISP's can read slower than the hosts past it:
            watch how it changes, not its level. Point at a time for its values;
            click it for the details.
          </q-card-section>
          <q-card-section class="q-pt-none">
            <div class="roundTripChart">
              <EChart
                :option="roundTripOption"
                group="measurements"
                @pick="(x: number) => pin_('rtt', x)"
              />
            </div>
            <MeasurementsDetails
              v-if="details?.chart === 'rtt'"
              :title="details.title"
              :columns="details.columns"
              :rows="details.rows"
              @close="pinned = undefined"
            />
          </q-card-section>
        </q-card>

        <q-card class="pageCard chartCard">
          <q-card-section class="q-pb-none">
            <div class="text-h6">Loss</div>
          </q-card-section>
          <q-card-section class="caption q-pt-xs">
            The share of each burst's probes not answered. The ISP's router
            answers such probes last, so its loss alone, not seen at the public
            hosts, is not real loss. Zoom with the wheel, or the slider below;
            the other charts shown follow.
          </q-card-section>
          <q-card-section class="q-pt-none">
            <div class="lossChart">
              <EChart
                :option="lossOption"
                group="measurements"
                @pick="(x: number) => pin_('loss', x)"
              />
            </div>
            <MeasurementsDetails
              v-if="details?.chart === 'loss'"
              :title="details.title"
              :columns="details.columns"
              :rows="details.rows"
              @close="pinned = undefined"
            />
          </q-card-section>
        </q-card>
      </template>

      <q-card
        v-if="shows_('wifi') && wifiSignal.length > 0"
        class="pageCard chartCard"
      >
        <q-card-section class="q-pb-none">
          <div class="text-h6">Wi-Fi</div>
        </q-card-section>
        <q-card-section class="caption q-pt-xs">
          This host's Wi-Fi, read from its OS: each interval's average. Signal
          quality: 0% is -100 dBm, 100% is -50 dBm. A new access point is a new
          line. Click a time for the details.
        </q-card-section>
        <q-card-section class="q-pt-none">
          <div class="smallChart">
            <EChart
              :option="wifiSignalOption"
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
            This host's traffic through each network with a gateway, read from
            its OS: each interval's average - received above the axis, sent
            below. Click a time for the details.
          </q-card-section>
          <q-card-section class="q-pt-none">
            <div class="trafficChart">
              <EChart
                :option="trafficOption"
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
          Errors, drops and TCP retransmits: each interval's average.
        </q-card-section>
        <q-card-section v-if="trouble.length > 0" class="q-pt-none">
          <div class="smallChart">
            <EChart
              :option="troubleOption"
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

.roundTripChart {
  height: 380px;
}

.lossChart {
  height: 260px;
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
