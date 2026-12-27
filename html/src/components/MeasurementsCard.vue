<script setup lang="ts">
/**
 *  Measurements as one chart - round-trip times, DNS lookups, Wi-Fi signal or traffic, a toggle choosing among those there are -
 *  over the last 24 hours (each interval, from the day documents) or the last hour (each probe and each reading, which
 *  WTF keeps in memory). Of a device or a network, on its page, with a link to all of them on the Measurements page; or
 *  of every one, one section only, as the Measurements page shows the last hour. A spinner until the first fetch
 *  answers (a Debug build can take seconds); says so when there are none. Refreshes every minute, the last hour every
 *  30 seconds.
 */
import { DateTime } from 'luxon';
import { computed, onMounted, onUnmounted, ref, shallowRef, watch } from 'vue';

import EChart from 'components/EChart.vue';
import { IEvent } from 'src/models/IEvent';
import { IMeasurementDay, IMeasurementRecent } from 'src/models/IMeasurements';
import {
  fetchMeasurements,
  fetchRecentMeasurements,
  MeasurementsOf,
} from 'src/proxy/API';
import {
  chartValue,
  color,
  fetchDeviceNames,
  fetchHost,
  fetchInterfaceNames,
  fetchNetworkNames,
  formatValue,
  INames,
  IReadoutParam,
  IRecentSeries,
  ISeries,
  keyShown,
  legendWithKeyFirst,
  kDNSKinds,
  kFailedLookupMarksName,
  kGrid,
  kLostColor,
  kLostMarksName,
  kProbedKinds,
  kTrafficKinds,
  lineData,
  lossMarks,
  lostKey,
  readoutHTML,
  readoutTooltip,
  roundTripText,
  sampleLineData,
  seriesOfDays,
  seriesOfKinds,
  seriesOfRecent,
  shortName,
  showSymbol,
  utcDaysOf,
} from 'src/utils/Measurements';
import { useViewOptions } from 'src/utils/ViewOptions';

type Range_ = '24h' | '1h';
type Section_ = 'roundTrip' | 'dns' | 'wifi' | 'traffic';

const props = defineProps<{
  of?: MeasurementsOf; // none: every one's
  range?: Range_; // given: that range, with no toggle for it
  section?: Section_; // given: that section only
  events?: IEvent[]; // to mark
}>();

const kRanges_: { value: Range_; label: string; text: string }[] = [
  { value: '24h', label: '24 hours', text: 'the last 24 hours' },
  { value: '1h', label: 'Last hour', text: 'the last hour' },
];
const kRefreshIntervals_: Record<Range_, number> = {
  '24h': 60 * 1000,
  '1h': 30 * 1000,
};
const kSections_: { name: Section_; label: string }[] = [
  { name: 'roundTrip', label: 'Round-trip time' },
  { name: 'dns', label: 'DNS' },
  { name: 'wifi', label: 'Wi-Fi signal' },
  { name: 'traffic', label: 'Traffic' },
];

// The range last chosen, where there is a choice - kept in this browser
const cardUserOptions = useViewOptions('Measurements-Card-User-Options', {
  Range: '24h' as Range_,
});
if (!kRanges_.some((r) => r.value === cardUserOptions.value.Range)) {
  cardUserOptions.value.Range = '24h';
}
const range = computed(
  (): Range_ => props.range ?? cardUserOptions.value.Range
);

const documents = ref<IMeasurementDay[]>([]);
const recent = ref<IMeasurementRecent[]>([]);
// whether a fetch has answered; and why the last one failed, if it did
const loaded = ref(false);
const loadError = ref<string | undefined>();
// what the series are named by (INames)
const interfaceNames = ref(new Map<string, string>());
const networkNames = ref(new Map<string, string>());
const hostName = ref<string | undefined>();
const end = shallowRef(DateTime.local());
const start = computed(() =>
  end.value.minus(range.value === '1h' ? { hours: 1 } : { hours: 24 })
);

// Loads are numbered, and only the latest one's answer is shown: an earlier one, for the range or device shown before,
// can answer after it
let lastLoad_ = 0;
let loading_ = false; // the latest load has not answered yet
async function load() {
  const thisLoad = ++lastLoad_;
  const isLatest = () => thisLoad === lastLoad_;
  loading_ = true;
  const now = DateTime.local();
  try {
    if (range.value === '1h') {
      const fetched = await fetchRecentMeasurements(props.of);
      if (!isLatest()) {
        return;
      }
      recent.value = fetched;
    } else {
      const fetched = await Promise.all(
        utcDaysOf(now.minus({ hours: 24 }), now).map((d) =>
          fetchMeasurements(d, props.of)
        )
      );
      if (!isLatest()) {
        return;
      }
      documents.value = fetched.flat();
    }
    end.value = now;
    loaded.value = true;
    loadError.value = undefined;
  } catch (e) {
    // what was shown stays; the next refresh tries again
    if (isLatest()) {
      loadError.value = e instanceof Error ? e.message : String(e);
    }
  } finally {
    if (isLatest()) {
      loading_ = false;
    }
  }
}

let refreshTimer: ReturnType<typeof setInterval> | undefined;
function startLoading_() {
  clearInterval(refreshTimer);
  void load();
  refreshTimer = setInterval(() => {
    // not while a load runs: this one would discard it, so a load slower than the interval would never be shown
    if (!loading_) {
      void load();
    }
  }, kRefreshIntervals_[range.value]);
}
onMounted(() => {
  startLoading_();
  void fetchInterfaceNames().then((names) => (interfaceNames.value = names));
  void fetchNetworkNames().then((names) => (networkNames.value = names));
  void fetchHost().then((h) => (hostName.value = h?.name));
});
onUnmounted(() => clearInterval(refreshTimer));
// another device or network (not just another object naming the same one), or the other range
watch(
  () => `${JSON.stringify(props.of)} ${range.value}`,
  () => {
    documents.value = [];
    recent.value = [];
    loaded.value = false;
    loadError.value = undefined;
    startLoading_();
  }
);

// the watched devices' names - fetched once one's series is shown, as all the devices are fetched for them
const deviceNames = ref(new Map<string, string>());
let deviceNamesFetched_ = false;
watch([documents, recent], ([docs, samples]) => {
  if (
    !deviceNamesFetched_ &&
    [...docs, ...samples].some((d) => d.series.kind === 'Device')
  ) {
    deviceNamesFetched_ = true;
    void fetchDeviceNames().then((names) => (deviceNames.value = names));
  }
});
const names = computed(
  (): INames => ({
    interfaces: interfaceNames.value,
    devices: deviceNames.value,
    networks: networkNames.value,
    host: hostName.value,
  })
);

// the series with something in the range: the 24 hours' intervals, or the last hour's samples
type Charted_ = ISeries | IRecentSeries;
const charted = computed((): Charted_[] =>
  range.value === '1h'
    ? seriesOfRecent(recent.value, names.value)
        .map((s) => ({
          ...s,
          samples: s.samples.filter((x) => x.t >= start.value.toMillis()),
        }))
        .filter((s) => s.samples.length > 0)
    : seriesOfDays(documents.value, start.value, end.value, names.value).filter(
        (s) => s.points.length > 0
      )
);

// each section's series
const bySection = computed((): Record<Section_, Charted_[]> => {
  const all = charted.value;
  const traffic = seriesOfKinds(all, kTrafficKinds);
  const onGatewayNetworks = traffic.filter((s) => s.onGatewayNetwork);
  return {
    roundTrip: seriesOfKinds(all, kProbedKinds),
    dns: seriesOfKinds(all, kDNSKinds),
    wifi: seriesOfKinds(all, ['WiFi-Signal-Quality']),
    // beside a network with a gateway, this host's own (docker's) are left out, as on the Measurements page
    traffic: onGatewayNetworks.length > 0 ? onGatewayNetworks : traffic,
  };
});
const sections = computed(() =>
  kSections_.filter(
    (s) =>
      (props.section === undefined || s.name === props.section) &&
      bySection.value[s.name].length > 0
  )
);
const chosen = ref<Section_ | undefined>();
const section = computed(
  () =>
    sections.value.find((s) => s.name === chosen.value)?.name ??
    sections.value[0]?.name
);
const shown = computed(() =>
  section.value === undefined ? [] : bySection.value[section.value]
);
// a time per probe or lookup, some lost - not values read from the OS
const isTimed = computed(
  () => section.value === 'roundTrip' || section.value === 'dns'
);
const shownById = computed(() => new Map(shown.value.map((s) => [s.id, s])));

const rangeText = computed(
  () => kRanges_.find((r) => r.value === range.value)?.text ?? ''
);
const title = computed(() => {
  const what =
    props.section === undefined
      ? 'Measurements'
      : kSections_.find((s) => s.name === props.section)?.label;
  return `${what}, ${rangeText.value}`;
});
const emptyText = computed(() => {
  const of =
    props.of === undefined
      ? ''
      : 'device' in props.of
      ? ' of this device'
      : ' of this network';
  const nothing = `Nothing measured${of} in ${rangeText.value}.`;
  if (props.section !== undefined) {
    return nothing;
  }
  return range.value === '1h'
    ? `${nothing} WTF keeps the last hour's samples in memory, so none from before it started.`
    : `${nothing} WTF probes each network's gateways, the devices you watch (on a device's Details tab), and the ISP and public hosts through the network holding the default route; it times DNS lookups, and reads the Wi-Fi and traffic of the machine it runs on.`;
});

// The readout, the 24 hours: each line's interval average at the time pointed at
function dayTooltip_(params: unknown): string {
  const list = params as IReadoutParam[];
  if (list.length === 0) {
    return '';
  }
  const lines = [];
  for (const param of list) {
    const s = shownById.value.get(param.seriesId) as ISeries | undefined;
    const p = s?.points.find((x) => x.t === param.value[0]);
    if (s !== undefined && p !== undefined) {
      lines.push({
        color: param.color,
        value: isTimed.value
          ? roundTripText(s.kind, p, p.average)
          : formatValue(s.kind, p.average),
        name: shortName(s),
      });
    }
  }
  return readoutHTML(list[0].value[0], undefined, lines);
}

// what a point of the last hour's chart carries: the sample's own value - or, a lost probe's mark (its series'
// markPoint), where it is
interface ISamplePoint_ {
  value: [number, number | null];
  raw?: number;
}
interface ISampleParam_ {
  componentType?: string;
  seriesId: string;
  color: string;
  data: ISamplePoint_ & { coord?: [number, number] };
}

// The readout, the last hour: a probe pointed at, or each line's reading at the time pointed at
function sampleTooltip_(params: unknown): string {
  const list = (Array.isArray(params) ? params : [params]) as ISampleParam_[];
  if (list.length === 0) {
    return '';
  }
  const lines = [];
  let t: number | undefined;
  for (const param of list) {
    const s = shownById.value.get(param.seriesId);
    const lost = param.componentType === 'markPoint';
    const at = lost ? param.data.coord : param.data.value;
    if (s !== undefined && at !== undefined && at[1] !== null) {
      t ??= at[0];
      lines.push({
        color: lost ? kLostColor : param.color,
        value: lost
          ? section.value === 'dns'
            ? 'failed'
            : 'lost'
          : formatValue(s.kind, param.data.raw),
        name: shortName(s),
      });
    }
  }
  return t === undefined ? '' : readoutHTML(t, undefined, lines);
}

function yAxis_(s: Section_ | undefined) {
  switch (s) {
    case 'wifi':
      return { type: 'value', name: '%', min: 0, max: 100 };
    case 'traffic':
      return {
        type: 'value',
        name: 'Mbit/s',
        axisLabel: { formatter: (v: number) => `${Math.abs(v)}` },
      };
    default:
      return { type: 'value', name: 'ms', min: 0 };
  }
}

// whether the legend shows the lost probes' key (the lines hide their own marks)
const legendShown = ref<Record<string, boolean>>({});

// The 24 hours: each series' interval averages - a round-trip line with a red mark where an interval lost probes;
// traffic received above the axis and sent below it, one color per interface
function dayOption_() {
  const traffic = section.value === 'traffic';
  const shownDays = shown.value as ISeries[];
  const names = [...new Set(shownDays.map((s) => s.name))];
  const marks = isTimed.value
    ? lossMarks(
        shownDays,
        (p) => p.average,
        legendShown.value,
        section.value === 'dns' ? kFailedLookupMarksName : kLostMarksName
      )
    : undefined;
  return {
    animation: false,
    tooltip: readoutTooltip(dayTooltip_),
    grid: kGrid,
    xAxis: {
      type: 'time',
      min: start.value.toMillis(),
      max: end.value.toMillis(),
      // midnight as the day it starts: the 24 hours span two
      axisLabel: { formatter: { day: '{MMM} {d}' } },
    },
    yAxis:
      marks?.top === undefined
        ? yAxis_(section.value)
        : { ...yAxis_(section.value), max: marks.top },
    series: [
      ...shownDays.map((s, i) => {
        const c = color(traffic ? names.indexOf(s.name) : i);
        const sign = s.kind === 'Bytes-Sent' ? -1 : 1;
        return {
          id: s.id,
          name: s.name,
          type: 'line',
          showSymbol: showSymbol(s),
          connectNulls: false,
          itemStyle: { color: c },
          lineStyle: { color: c, width: 2 },
          ...(traffic ? { areaStyle: { color: c, opacity: 0.12 } } : {}),
          data: lineData(s, (p) =>
            p.average === undefined
              ? undefined
              : sign * chartValue(s.kind, p.average)
          ),
          ...(marks === undefined ? {} : { markPoint: marks.markPointOf(s) }),
        };
      }),
      ...(marks?.key ?? []),
    ],
  };
}

// The last hour: each probe a dot - a lost one a red mark along the plot's top - and each reading a point of its line;
// traffic received above the axis and sent below it, one color per interface
function sampleOption_() {
  const timed = isTimed.value;
  const traffic = section.value === 'traffic';
  const shownSamples = shown.value as IRecentSeries[];
  const names = [...new Set(shownSamples.map((s) => s.name))];
  // the plot's top, a little above every answer: where a lost probe is marked
  const answered = shownSamples.flatMap((s) =>
    s.samples.flatMap((x) => (x.value === undefined ? [] : [x.value]))
  );
  const top = Math.max(1, Math.ceil(Math.max(0, ...answered) * 1.15));
  // the lost probes: each series' own marks, along the top - and the legend's key, if any were lost
  const kLostName = section.value === 'dns' ? 'Failed lookups' : 'Lost probes';
  const anyLost =
    timed &&
    shownSamples.some((s) => s.samples.some((x) => x.value === undefined));
  const lostMarksOf = (s: IRecentSeries) => ({
    symbol: 'triangle',
    symbolSize: 9,
    animation: false,
    label: { show: false },
    itemStyle: { color: kLostColor },
    data: keyShown(kLostName, legendShown.value)
      ? s.samples
          .filter((x) => x.value === undefined)
          .map((x) => ({ coord: [x.t, top] }))
      : [],
  });
  return {
    animation: false,
    tooltip: timed
      ? { ...readoutTooltip(sampleTooltip_), trigger: 'item' }
      : readoutTooltip(sampleTooltip_),
    grid: kGrid,
    xAxis: {
      type: 'time',
      min: start.value.toMillis(),
      max: end.value.toMillis(),
    },
    yAxis: timed
      ? { type: 'value', name: 'ms', min: 0, max: top }
      : yAxis_(section.value),
    series: [
      ...shownSamples.map((s, i) => {
        const c = color(traffic ? names.indexOf(s.name) : i);
        if (timed) {
          return {
            id: s.id,
            name: s.name,
            type: 'scatter',
            symbolSize: 5,
            clip: false,
            itemStyle: { color: c },
            data: s.samples.flatMap((x): ISamplePoint_[] =>
              x.value === undefined
                ? []
                : [{ value: [x.t, x.value], raw: x.value }]
            ),
            markPoint: lostMarksOf(s),
          };
        }
        const sign = s.kind === 'Bytes-Sent' ? -1 : 1;
        return {
          id: s.id,
          name: s.name,
          type: 'line',
          showSymbol: false,
          connectNulls: false,
          itemStyle: { color: c },
          lineStyle: { color: c, width: 1.5 },
          ...(traffic ? { areaStyle: { color: c, opacity: 0.12 } } : {}),
          data: sampleLineData(s, (v) => sign * chartValue(s.kind, v)),
        };
      }),
      ...(anyLost ? [lostKey(kLostName, 'triangle')] : []),
    ],
  };
}

const option = computed(() => {
  const o = range.value === '1h' ? sampleOption_() : dayOption_();
  return { ...o, legend: legendWithKeyFirst(o.series) };
});
</script>

<template>
  <q-card class="pageCard">
    <q-card-section class="row items-center q-gutter-sm titleRow">
      <div class="text-subtitle2">{{ title }}</div>
      <q-space />
      <q-btn-toggle
        v-if="props.section === undefined && sections.length > 1"
        :model-value="section"
        @update:model-value="(v: Section_) => (chosen = v)"
        dense
        no-caps
        unelevated
        toggle-color="primary"
        :options="sections.map((s) => ({ label: s.label, value: s.name }))"
      />
      <q-btn-toggle
        v-if="props.range === undefined"
        v-model="cardUserOptions.Range"
        dense
        no-caps
        unelevated
        toggle-color="primary"
        :options="kRanges_.map((r) => ({ label: r.label, value: r.value }))"
      />
      <q-btn
        v-if="props.of !== undefined && props.range === undefined"
        flat
        dense
        no-caps
        color="primary"
        label="All its measurements"
        icon-right="chevron_right"
        :to="{ path: '/measurements', query: { ...props.of, tab: section } }"
      />
    </q-card-section>
    <q-card-section class="q-pt-none">
      <div v-if="section !== undefined" class="chart">
        <EChart
          :option="option"
          :events="events"
          @legend="(shown) => (legendShown = shown)"
        />
      </div>
      <div v-else-if="!loaded && loadError !== undefined" class="emptyState">
        Could not load the measurements: {{ loadError }}. Trying again every
        {{ range === '1h' ? '30 seconds' : 'minute' }}.
      </div>
      <div v-else-if="!loaded" class="row justify-center q-pa-md">
        <q-spinner size="2em" />
      </div>
      <div v-else class="emptyState">{{ emptyText }}</div>
    </q-card-section>
  </q-card>
</template>

<style lang="scss" scoped>
.titleRow {
  padding-bottom: 0;
}

.chart {
  height: 260px;
}

.emptyState {
  color: $grey-8;
}
</style>
