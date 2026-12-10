<script setup lang="ts">
/**
 *  How one network is doing now, for the home page: a verdict, each hop on the way out with its last hour, this machine's
 *  traffic, and the devices watched on it - from the last hour's measurements (.../measurements/recent), refreshed.
 */
import { computed, onMounted, onUnmounted, ref } from 'vue';

import { IDevice } from 'src/models/device/IDevice';
import { IMeasurementRecent, MeasurementKind } from 'src/models/IMeasurements';
import { INetwork } from 'src/models/network/INetwork';
import {
  FormatLocation,
  GetDeviceIDsInNetwork,
  GetDevicesForNetworkLink,
  GetNetworkLink,
  GetNetworkName,
} from 'src/models/network/Utils';
import { PluralizeNoun } from 'src/utils/Linguistics';
import { fetchRecentMeasurements } from 'src/proxy/API';
import { kPublicHostOperators } from 'src/utils/PublicHosts';
import {
  HealthStatus,
  HopKind,
  effectiveStatus,
  IHopHealth,
  groupByGaps,
  hopHealth,
  kHops,
  samplesOf,
  statusColor,
  verdict,
} from 'src/utils/Health';

import Sparkline from 'src/components/Sparkline.vue';

const props = defineProps<{
  network: INetwork;
  devices: IDevice[]; // those known: for the watched devices' names, and the count
}>();

const kRefreshSeconds_ = 15;

const recent = ref<IMeasurementRecent[]>();
const loadedAt = ref(Date.now());
const loadError = ref<string>();

// Loads are numbered, and only the latest one's answer is shown
let lastLoad_ = 0;
let loading_ = false;
async function load() {
  const thisLoad = ++lastLoad_;
  loading_ = true;
  try {
    const fetched = await fetchRecentMeasurements({
      network: props.network.id,
    });
    if (thisLoad === lastLoad_) {
      recent.value = fetched;
      loadedAt.value = Date.now();
      loadError.value = undefined;
    }
  } catch (e) {
    if (thisLoad === lastLoad_) {
      loadError.value = e instanceof Error ? e.message : String(e);
    }
  } finally {
    if (thisLoad === lastLoad_) {
      loading_ = false;
    }
  }
}
let timer: ReturnType<typeof setInterval> | undefined;
onMounted(() => {
  void load();
  timer = setInterval(() => {
    if (!loading_) {
      void load();
    }
  }, kRefreshSeconds_ * 1000);
});
onUnmounted(() => clearInterval(timer));

const hops = computed(
  () =>
    Object.fromEntries(
      kHops.map((h) => [h, hopHealth(recent.value ?? [], h, loadedAt.value)])
    ) as Record<HopKind, IHopHealth>
);
const theVerdict = computed(() => verdict(hops.value));

const kHopNames_: Record<HopKind, string> = {
  Gateway: 'Your router',
  ISP: "Your ISP's first router",
  Internet: 'The internet',
};
function targetsText(hop: HopKind, h: IHopHealth): string {
  if (hop === 'Internet') {
    return h.targets.map((t) => kPublicHostOperators[t] ?? t).join(', ');
  }
  return h.targets.join(', ');
}
function healthText(h: IHopHealth): string {
  if (h.status === 'none') {
    return 'not measured';
  }
  if (h.roundTripMS === undefined) {
    return 'no answer';
  }
  const lost =
    h.lossPercent !== undefined && h.lossPercent > 0
      ? `, ${h.lossPercent.toFixed(0)}% lost`
      : '';
  return `${h.roundTripMS.toFixed(1)} ms${lost}`;
}
function textColor(s: HealthStatus): string {
  return s === 'normal' || s === 'none' ? '' : `text-${statusColor(s)}`;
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

// The devices watched on this network: their names (by the addresses they have), and how each is doing
const watched = computed(() => {
  const r = (recent.value ?? []).filter((x) => x.series.kind === 'Device');
  const targets = [
    ...new Set(r.flatMap((x) => (x.series.target ? [x.series.target] : []))),
  ];
  return targets
    .map((t) => {
      const device = props.devices.find((d) =>
        Object.values(d.attachedNetworks ?? {}).some((a) =>
          (a.localAddresses ?? []).includes(t)
        )
      );
      return {
        target: t,
        name: device?.name ?? t,
        link: device ? `/#/device/${device.id}` : undefined,
        health: hopHealth(
          r.filter((x) => x.series.target === t),
          'Device',
          loadedAt.value
        ),
      };
    })
    .sort((a, b) => a.name.localeCompare(b.name));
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
  <q-card class="pageCard">
    <q-card-section class="row items-center q-pb-sm">
      <div class="col">
        <a class="text-h6" :href="GetNetworkLink(network)">{{
          GetNetworkName(network)
        }}</a>
        <span v-if="ispText" class="q-ml-sm text-grey-7">{{ ispText }}</span>
      </div>
      <div class="col-auto">
        <q-badge
          :color="statusColor(theVerdict.status)"
          class="text-subtitle1 q-px-md q-py-xs"
        >
          {{ theVerdict.text }}
        </q-badge>
      </div>
    </q-card-section>

    <q-card-section class="q-pt-none">
      <div v-if="loadError" class="text-negative">
        Could not load its measurements: {{ loadError }}
      </div>
      <div class="row items-start no-wrap q-col-gutter-sm">
        <template v-for="(hop, i) in kHops" :key="hop">
          <div v-if="i > 0" class="col-auto self-center">
            <q-icon name="arrow_forward" size="sm" color="grey-6" />
          </div>
          <div class="col">
            <div class="text-caption text-grey-7">{{ kHopNames_[hop] }}</div>
            <div
              class="text-subtitle1"
              :class="textColor(effectiveStatus(hops, hop))"
            >
              {{ healthText(hops[hop]) }}
            </div>
            <Sparkline
              :values="hops[hop].bursts.map((b) => b.roundTripMS)"
              :lost="hops[hop].bursts.map((b) => b.lost)"
              :width="160"
            />
            <div
              class="text-caption text-grey-6 truncateWithElipsis"
              :title="hops[hop].targets.join(', ')"
            >
              {{ targetsText(hop, hops[hop]) }}
            </div>
          </div>
        </template>
      </div>
    </q-card-section>

    <q-separator inset />

    <q-card-section>
      <div class="text-caption text-grey-7">This machine's traffic</div>
      <div>
        in {{ mbits(received.now) }} / out {{ mbits(sent.now) }} Mbit/s now -
        peak {{ mbits(received.peak) }} / {{ mbits(sent.peak) }} in the last
        hour
      </div>
      <Sparkline :values="received.line" :width="320" color="#00b894" />
    </q-card-section>

    <q-card-section class="q-pt-none">
      <div class="text-caption text-grey-7">Watched devices</div>
      <div v-if="watched.length === 0" class="text-grey-6">
        None watched on this network
      </div>
      <div class="row q-gutter-sm">
        <q-chip
          v-for="w in watched"
          :key="w.target"
          outline
          :color="statusColor(w.health.status)"
          dense
        >
          <a v-if="w.link" :href="w.link">{{ w.name }}</a
          ><span v-else>{{ w.name }}</span>
          <span class="q-ml-xs text-grey-8">{{ healthText(w.health) }}</span>
        </q-chip>
      </div>
    </q-card-section>

    <q-card-actions align="left" class="q-px-md">
      <a :href="GetDevicesForNetworkLink(network)"
        >{{ deviceCount }} {{ PluralizeNoun('device', deviceCount) }}</a
      >
      <span class="q-mx-sm text-grey-5">|</span>
      <a :href="`/#/measurements?network=${network.id}`">Measurements</a>
    </q-card-actions>
  </q-card>
</template>
