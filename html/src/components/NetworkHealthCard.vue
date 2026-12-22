<script setup lang="ts">
/**
 *  How one network is doing now, for the home page: a verdict, each hop on the way out - and DNS - with its last hour, this
 *  machine's traffic, and the devices watched on it. The backend judges each hop and device against its own usual round trip
 *  (.../health); the last hour's samples (.../measurements/recent) draw the sparklines and the traffic. Refreshed.
 */
import { computed, onMounted, onUnmounted, ref } from 'vue';

import { IDevice } from 'src/models/device/IDevice';
import {
  HealthStatus,
  IMeasurementRecent,
  INetworkHealth,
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
import { fetchNetworkHealth, fetchRecentMeasurements } from 'src/proxy/API';
import { kPublicHostOperators } from 'src/utils/PublicHosts';
import {
  HopKind,
  IBurst,
  burstsOf,
  groupByGaps,
  kHops,
  samplesOf,
  statusColor,
  verdictText,
} from 'src/utils/Health';

import Sparkline from 'src/components/Sparkline.vue';

const props = defineProps<{
  network: INetwork;
  devices: IDevice[]; // those known: for the watched devices' names, and the count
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

const hops = computed(() =>
  kHops.map((kind) => ({
    kind,
    health: health.value?.hops.find((h) => h.kind === kind),
    bursts: burstsOf(recent.value ?? [], kind),
  }))
);

const kHopNames_: Record<HopKind, string> = {
  Gateway: 'Your router',
  ISP: "Your ISP's first router",
  Internet: 'The internet',
  DNS: 'DNS',
};
function targetsText(hop: HopKind, h?: IProbedHealth): string {
  if (hop === 'DNS') {
    return 'looking up new names';
  }
  const targets = h?.targets ?? [];
  if (hop === 'Internet') {
    return targets.map((t) => kPublicHostOperators[t] ?? t).join(', ');
  }
  return targets.join(', ');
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
function usualText(h?: IProbedHealth): string | undefined {
  return h?.usual === undefined ? undefined : `usual ${h.usual.toFixed(1)}`;
}
// what it was judged by
function limitsTitle(h?: IProbedHealth): string | undefined {
  if (h === undefined) {
    return undefined;
  }
  const from =
    h.usual === undefined
      ? 'fixed limits: under a day of its past measurements'
      : `from its usual, ${h.usual.toFixed(1)} ms over the last week`;
  return `Slow above ${h.slowAbove.toFixed(
    1
  )} ms, bad above ${h.badAbove.toFixed(1)} ms - ${from}`;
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

// The devices watched on this network: their names (by the addresses they have), and how each is doing
const watched = computed(() =>
  (health.value?.watchedDevices ?? [])
    .map((h) => {
      const t = h.targets?.[0] ?? '';
      const device = props.devices.find((d) =>
        Object.values(d.attachedNetworks ?? {}).some((a) =>
          (a.localAddresses ?? []).includes(t)
        )
      );
      return {
        target: t,
        name: device?.name ?? t,
        link: device ? `/#/device/${device.id}` : undefined,
        health: h,
      };
    })
    .sort((a, b) => a.name.localeCompare(b.name))
);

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
          :color="stale ? 'grey' : statusColor(health?.status)"
          class="text-subtitle1 q-px-md q-py-xs"
        >
          {{ health ? verdictText(health) : loadError ? 'Unknown' : 'Loading' }}
        </q-badge>
      </div>
    </q-card-section>

    <q-card-section class="q-pt-none">
      <div v-if="errorText" class="text-negative q-mb-sm">
        {{ errorText }}
      </div>
      <div
        class="row items-start no-wrap q-col-gutter-sm"
        :class="{ stale: stale }"
      >
        <template v-for="(hop, i) in hops" :key="hop.kind">
          <div v-if="i > 0" class="col-auto self-center">
            <q-separator v-if="hop.kind === 'DNS'" vertical class="beforeDNS" />
            <q-icon v-else name="arrow_forward" size="sm" color="grey-6" />
          </div>
          <div class="col">
            <div class="text-caption text-grey-7">
              {{ kHopNames_[hop.kind] }}
            </div>
            <div class="text-subtitle1">
              <q-tooltip>{{ limitsTitle(hop.health) }}</q-tooltip>
              <span :class="textColor(hop.health?.status)">{{
                healthText(hop.health)
              }}</span>
              <span
                v-if="usualText(hop.health)"
                class="q-ml-sm text-caption text-grey-6"
                >{{ usualText(hop.health) }}</span
              >
            </div>
            <Sparkline
              :values="hop.bursts.map((b) => b.roundTripMS)"
              :marks="hop.bursts.map(lostText)"
              :width="160"
            />
            <div class="text-caption text-grey-6 truncateWithElipsis">
              <q-tooltip>{{ targetsTitle(hop.kind, hop.health) }}</q-tooltip>
              {{ targetsText(hop.kind, hop.health) }}
            </div>
          </div>
        </template>
      </div>
    </q-card-section>

    <q-separator inset />

    <q-card-section :class="{ stale: stale }">
      <div class="text-caption text-grey-7">This machine's traffic</div>
      <div>
        in {{ mbits(received.now) }} / out {{ mbits(sent.now) }} Mbit/s now -
        peak {{ mbits(received.peak) }} / {{ mbits(sent.peak) }} in the last
        hour
      </div>
      <Sparkline :values="received.line" :width="320" color="#00b894" />
    </q-card-section>

    <q-card-section class="q-pt-none" :class="{ stale: stale }">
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
          ><q-tooltip>{{ `${w.target}\n${limitsTitle(w.health)}` }}</q-tooltip>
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

<style scoped>
.stale {
  opacity: 0.4;
}

/* DNS is no hop past the internet: a line, not an arrow */
.beforeDNS {
  height: 4em;
  margin: 0 0.5em;
}
</style>
