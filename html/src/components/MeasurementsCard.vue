<script setup lang="ts">
/**
 *  A device's or a network's measurements over the last 24 hours, as one chart - its round-trip times, Wi-Fi signal or
 *  traffic, a toggle choosing among those it has - and a link to all of them on the Measurements page. A spinner until
 *  the first fetch answers (a Debug build can take seconds); says so when it has none. Refreshes every minute.
 */
import { DateTime } from 'luxon';
import { computed, onMounted, onUnmounted, ref, shallowRef, watch } from 'vue';

import EChart from 'components/EChart.vue';
import { IMeasurementDay } from 'src/models/IMeasurements';
import { fetchMeasurements, MeasurementsOf } from 'src/proxy/API';
import {
  chartValue,
  color,
  fetchDeviceNames,
  fetchInterfaceNames,
  formatValue,
  IReadoutParam,
  ISeries,
  kGrid,
  kProbedKinds,
  kTrafficKinds,
  lineData,
  readoutHTML,
  readoutTooltip,
  seriesOfDays,
  seriesOfKinds,
  shortName,
  showSymbol,
  utcDaysOf,
} from 'src/utils/Measurements';

const props = defineProps<{ of: MeasurementsOf }>();

const kHours_ = 24;
const kRefreshInterval_ = 60 * 1000;

type Section_ = 'roundTrip' | 'wifi' | 'traffic';
const kSections_: { name: Section_; label: string }[] = [
  { name: 'roundTrip', label: 'Round-trip time' },
  { name: 'wifi', label: 'Wi-Fi signal' },
  { name: 'traffic', label: 'Traffic' },
];

const documents = ref<IMeasurementDay[]>([]);
// whether a fetch has answered; and why the last one failed, if it did
const loaded = ref(false);
const loadError = ref<string | undefined>();
const interfaceNames = ref(new Map<string, string>());
const end = shallowRef(DateTime.local());
const start = computed(() => end.value.minus({ hours: kHours_ }));

async function load() {
  const now = DateTime.local();
  try {
    const results = await Promise.all(
      utcDaysOf(now.minus({ hours: kHours_ }), now).map((d) =>
        fetchMeasurements(d, props.of)
      )
    );
    documents.value = results.flat();
    end.value = now;
    loaded.value = true;
    loadError.value = undefined;
  } catch (e) {
    // what was shown stays; the next refresh tries again
    loadError.value = e instanceof Error ? e.message : String(e);
  }
}

let refreshTimer: ReturnType<typeof setInterval> | undefined;
onMounted(async () => {
  void load();
  refreshTimer = setInterval(() => void load(), kRefreshInterval_);
  interfaceNames.value = await fetchInterfaceNames();
});
onUnmounted(() => clearInterval(refreshTimer));
// another device or network (not just another object naming the same one)
watch(
  () => JSON.stringify(props.of),
  () => {
    documents.value = [];
    loaded.value = false;
    loadError.value = undefined;
    void load();
  }
);

// the watched devices' names - fetched once one's series is shown, as all the devices are fetched for them
const deviceNames = ref(new Map<string, string>());
let deviceNamesFetched_ = false;
watch(documents, (docs) => {
  if (!deviceNamesFetched_ && docs.some((d) => d.series.kind === 'Device')) {
    deviceNamesFetched_ = true;
    void fetchDeviceNames().then((names) => (deviceNames.value = names));
  }
});

// each section's series with intervals in the last 24 hours
const bySection = computed((): Record<Section_, ISeries[]> => {
  const all = seriesOfDays(
    documents.value,
    start.value,
    end.value,
    interfaceNames.value,
    deviceNames.value
  ).filter((s) => s.points.length > 0);
  const traffic = seriesOfKinds(all, kTrafficKinds);
  const onGatewayNetworks = traffic.filter((s) => s.onGatewayNetwork);
  return {
    roundTrip: seriesOfKinds(all, kProbedKinds),
    wifi: seriesOfKinds(all, ['WiFi-Signal-Quality']),
    // beside a network with a gateway, this host's own (docker's) are left out, as on the Measurements page
    traffic: onGatewayNetworks.length > 0 ? onGatewayNetworks : traffic,
  };
});
const sections = computed(() =>
  kSections_.filter((s) => bySection.value[s.name].length > 0)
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
const ofWhat = computed(() =>
  'device' in props.of ? 'this device' : 'this network'
);
const shownById = computed(() => new Map(shown.value.map((s) => [s.id, s])));

function tooltip_(params: unknown): string {
  const list = params as IReadoutParam[];
  if (list.length === 0) {
    return '';
  }
  const lines = [];
  for (const param of list) {
    const s = shownById.value.get(param.seriesId);
    const p = s?.points.find((x) => x.t === param.value[0]);
    if (s !== undefined && p !== undefined) {
      lines.push({
        color: param.color,
        value: formatValue(s.kind, p.average),
        name: shortName(s),
      });
    }
  }
  return readoutHTML(list[0].value[0], undefined, lines);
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

// each series' average; traffic received above the axis and sent below it, one color per interface
const option = computed(() => {
  const traffic = section.value === 'traffic';
  const names = [...new Set(shown.value.map((s) => s.name))];
  return {
    animation: false,
    tooltip: readoutTooltip(tooltip_),
    legend: { top: 0, type: 'scroll' },
    grid: kGrid,
    xAxis: {
      type: 'time',
      min: start.value.toMillis(),
      max: end.value.toMillis(),
      // midnight as the day it starts: the 24 hours span two
      axisLabel: { formatter: { day: '{MMM} {d}' } },
    },
    yAxis: yAxis_(section.value),
    series: shown.value.map((s, i) => {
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
      };
    }),
  };
});
</script>

<template>
  <q-card class="pageCard">
    <q-card-section class="row items-center q-gutter-sm titleRow">
      <div class="text-subtitle2">Measurements, the last 24 hours</div>
      <q-space />
      <q-btn-toggle
        v-if="sections.length > 1"
        :model-value="section"
        @update:model-value="(v: Section_) => (chosen = v)"
        dense
        no-caps
        unelevated
        toggle-color="primary"
        :options="sections.map((s) => ({ label: s.label, value: s.name }))"
      />
      <q-btn
        v-if="section !== undefined"
        flat
        dense
        no-caps
        color="primary"
        label="All its measurements"
        icon-right="chevron_right"
        :to="{ path: '/measurements', query: { ...of, tab: section } }"
      />
    </q-card-section>
    <q-card-section class="q-pt-none">
      <div v-if="section !== undefined" class="chart">
        <EChart :option="option" />
      </div>
      <div v-else-if="!loaded && loadError !== undefined" class="emptyState">
        Could not load the measurements: {{ loadError }}. Trying again every
        minute.
      </div>
      <div v-else-if="!loaded" class="row justify-center q-pa-md">
        <q-spinner size="2em" />
      </div>
      <div v-else class="emptyState">
        Nothing measured of {{ ofWhat }} in the last 24 hours. WTF probes each
        network's gateways, the devices you watch (on a device's Details tab),
        and the ISP and public hosts through the network holding the default
        route; it reads Wi-Fi and traffic from this host.
      </div>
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
