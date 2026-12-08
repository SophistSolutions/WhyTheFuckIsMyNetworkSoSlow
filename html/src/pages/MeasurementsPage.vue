<script setup lang="ts">
/**
 *  The Measurements page: one local day's measurements (GET /api/v1/measurements?day= - its days are UTC, so the two the
 *  local day overlaps are read), as charts - each series' round-trip time (a statistic of each interval's burst) and its
 *  loss - and a summary of each series. Today's refreshes every minute.
 */
import { DateTime } from 'luxon';
import { computed, onMounted, onUnmounted, ref, watch } from 'vue';

import EChart from 'components/EChart.vue';
import { IMeasurementDay } from 'src/models/IMeasurements';
import { fetchMeasurements } from 'src/proxy/API';
import { kPublicHostOperators } from 'src/utils/PublicHosts';
import { useViewOptions } from 'src/utils/ViewOptions';

type Statistic_ = 'averageMS' | 'p95MS' | 'minMS' | 'maxMS';
const kStatistics_: { label: string; value: Statistic_ }[] = [
  { label: 'Average', value: 'averageMS' },
  { label: 'p95', value: 'p95MS' },
  { label: 'Min', value: 'minMS' },
  { label: 'Max', value: 'maxMS' },
];

const kRefreshInterval_ = 60 * 1000;

// One interval of one series
interface IPoint_ {
  t: number; // the interval's start, in ms since the epoch
  intervalSeconds: number;
  tried: number;
  answered: number;
  minMS?: number;
  averageMS?: number;
  maxMS?: number;
  p95MS?: number;
  jitterMS?: number;
}

// One series: the intervals of its day documents in the day shown, in time order
interface ISeries_ {
  name: string;
  detail: string;
  isGateway: boolean;
  points: IPoint_[];
}

const day = ref(DateTime.local().startOf('day'));
// The statistic last charted - kept in this browser (the day shown starts at today)
const pageUserOptions = useViewOptions('Measurements-Page-User-Options', {
  Statistic: 'averageMS' as Statistic_,
});
const documents = ref<IMeasurementDay[]>([]);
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

function seriesLabel_(d: IMeasurementDay): { name: string; detail: string } {
  const network = (d.series.networkAddresses ?? []).join(', ');
  if (d.series.kind === 'Gateway') {
    return { name: `Gateway ${d.series.target}`, detail: network };
  }
  const operator = kPublicHostOperators[d.series.target];
  return {
    name: operator ? `${d.series.target} (${operator})` : d.series.target,
    detail: `through ${network}`,
  };
}

function valueAt_(column: (number | null)[] | undefined, i: number) {
  return column?.[i] ?? undefined;
}

const series = computed((): ISeries_[] => {
  const start = day.value.toMillis();
  const end = dayEnd.value.toMillis();
  const byKey = new Map<string, ISeries_>();
  for (const d of documents.value) {
    // the ID is the series' hash, then the day, then the interval's length: the hash names the series
    const key = d.id.split('-')[0];
    const s: ISeries_ = byKey.get(key) ?? {
      ...seriesLabel_(d),
      isGateway: d.series.kind === 'Gateway',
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
        minMS: valueAt_(d.minMS, i),
        averageMS: valueAt_(d.averageMS, i),
        maxMS: valueAt_(d.maxMS, i),
        p95MS: valueAt_(d.p95MS, i),
        jitterMS: valueAt_(d.jitterMS, i),
      });
    });
  }
  const result = [...byKey.values()];
  result.forEach((s) => s.points.sort((a, b) => a.t - b.t));
  // gateways first, then the public hosts
  result.sort((a, b) =>
    a.isGateway !== b.isGateway
      ? a.isGateway
        ? -1
        : 1
      : a.name.localeCompare(b.name)
  );
  return result;
});

// each series' points by start time, for the tooltips
const pointsByName = computed(
  () =>
    new Map(
      series.value.map((s) => [s.name, new Map(s.points.map((p) => [p.t, p]))])
    )
);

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

function escapeHTML_(s: string): string {
  return s.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');
}
function ms_(v: number | undefined): string {
  return v === undefined ? '-' : `${v.toFixed(1)} ms`;
}
function describe_(p: IPoint_): string {
  const loss = `loss ${Math.round(lossPercent_(p))}% (${p.answered} of ${
    p.tried
  } answered)`;
  if (p.averageMS === undefined) {
    return loss;
  }
  return `${ms_(p.averageMS)} average (min ${ms_(p.minMS)}, p95 ${ms_(
    p.p95MS
  )}, max ${ms_(p.maxMS)}), jitter ${ms_(p.jitterMS)}, ${loss}`;
}

interface ITooltipParam_ {
  seriesName: string;
  marker: string;
  value: [number, number | null];
}
function tooltip_(params: unknown): string {
  const list = params as ITooltipParam_[];
  if (list.length === 0) {
    return '';
  }
  const t = list[0].value[0];
  const lines = [
    `<b>${DateTime.fromMillis(t).toLocaleString(DateTime.TIME_SIMPLE)}</b>`,
  ];
  for (const param of list) {
    const p = pointsByName.value.get(param.seriesName)?.get(param.value[0]);
    if (p !== undefined) {
      lines.push(
        `${param.marker}${escapeHTML_(param.seriesName)}: ${describe_(p)}`
      );
    }
  }
  return lines.join('<br/>');
}

const commonOption = computed(() => ({
  animation: false,
  tooltip: { trigger: 'axis', formatter: tooltip_, confine: true },
  legend: { top: 0, type: 'scroll' },
  xAxis: {
    type: 'time',
    min: day.value.toMillis(),
    max: dayEnd.value.toMillis(),
  },
}));

const roundTripOption = computed(() => ({
  ...commonOption.value,
  grid: { left: 60, right: 24, top: 40, bottom: 28 },
  yAxis: { type: 'value', name: 'ms', min: 0 },
  dataZoom: [{ type: 'inside', filterMode: 'none' }],
  series: series.value.map((s) => ({
    name: s.name,
    type: 'line',
    showSymbol: false,
    connectNulls: false,
    data: lineData_(s, (p) => p[pageUserOptions.value.Statistic]),
  })),
}));

const lossOption = computed(() => ({
  ...commonOption.value,
  grid: { left: 60, right: 24, top: 40, bottom: 64 },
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
  series: series.value.map((s) => ({
    name: s.name,
    type: 'line',
    step: 'start',
    showSymbol: false,
    connectNulls: false,
    areaStyle: { opacity: 0.12 },
    data: lineData_(s, lossPercent_),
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
const summaries = computed(() =>
  series.value.map((s) => {
    const tried = s.points.reduce((sum, p) => sum + p.tried, 0);
    const answered = s.points.reduce((sum, p) => sum + p.answered, 0);
    const p95s = defined_(s.points.map((p) => p.p95MS));
    const maxes = defined_(s.points.map((p) => p.maxMS));
    return {
      name: s.name,
      detail: s.detail,
      intervals: s.points.length,
      intervalsWithLoss: s.points.filter((p) => p.answered < p.tried).length,
      median: median_(defined_(s.points.map((p) => p.averageMS))),
      worstP95: p95s.length === 0 ? undefined : Math.max(...p95s),
      max: maxes.length === 0 ? undefined : Math.max(...maxes),
      jitter: median_(defined_(s.points.map((p) => p.jitterMS))),
      lossPercent: tried === 0 ? 0 : ((tried - answered) * 100) / tried,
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

      <q-banner v-if="loadError" rounded class="errorBanner">
        <template v-slot:avatar>
          <q-icon name="mdi-alert-outline" color="negative" />
        </template>
        Could not load the measurements: {{ loadError }}
      </q-banner>

      <q-card
        v-if="!loading && !loadError && series.length === 0"
        class="pageCard chartCard"
      >
        <q-card-section class="emptyState">
          Nothing measured on this day. WTF measures every few minutes (see
          Settings); on Linux and macOS, probing needs WTF running as root.
        </q-card-section>
      </q-card>

      <template v-if="series.length > 0">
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
            {{
              kStatistics_.find((s) => s.value === pageUserOptions.Statistic)
                ?.label
            }}. Gateways show this host's network; the public hosts, everything
            to them too.
          </q-card-section>
          <q-card-section class="q-pt-none">
            <div class="roundTripChart">
              <EChart :option="roundTripOption" group="measurements" />
            </div>
          </q-card-section>
        </q-card>

        <q-card class="pageCard chartCard">
          <q-card-section class="q-pb-none">
            <div class="text-h6">Loss</div>
          </q-card-section>
          <q-card-section class="caption q-pt-xs">
            The share of each burst's probes not answered. Zoom with the wheel,
            or the slider below; both charts follow.
          </q-card-section>
          <q-card-section class="q-pt-none">
            <div class="lossChart">
              <EChart :option="lossOption" group="measurements" />
            </div>
          </q-card-section>
        </q-card>

        <q-card class="pageCard chartCard">
          <q-card-section class="q-pb-none">
            <div class="text-h6">The day, by series</div>
          </q-card-section>
          <q-card-section>
            <q-markup-table flat dense separator="horizontal">
              <thead>
                <tr>
                  <th class="text-left">Series</th>
                  <th class="text-right">Intervals</th>
                  <th class="text-right">Median</th>
                  <th class="text-right">Worst p95</th>
                  <th class="text-right">Max</th>
                  <th class="text-right">Jitter</th>
                  <th class="text-right">Loss</th>
                </tr>
              </thead>
              <tbody>
                <tr v-for="s in summaries" :key="s.name">
                  <td class="text-left">
                    <div>{{ s.name }}</div>
                    <div class="caption">{{ s.detail }}</div>
                  </td>
                  <td class="text-right">{{ s.intervals }}</td>
                  <td class="text-right">{{ ms_(s.median) }}</td>
                  <td class="text-right">{{ ms_(s.worstP95) }}</td>
                  <td class="text-right">{{ ms_(s.max) }}</td>
                  <td class="text-right">{{ ms_(s.jitter) }}</td>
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
              intervals' jitter - the average change between successive
              round-trip times.
            </div>
          </q-card-section>
        </q-card>
      </template>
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
.errorBanner,
.chartCard {
  width: 100%;
  max-width: 1400px;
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

.emptyState {
  color: $grey-8;
}

.statisticToggle {
  border: 1px solid $grey-4;
}
</style>
