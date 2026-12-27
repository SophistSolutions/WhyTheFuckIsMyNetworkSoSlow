<script setup lang="ts">
/**
 *  The home page answers its title: for each network this machine is on now that leads out (it has a gateway), how it is
 *  doing and where any trouble starts (NetworkHealthCard). Its options say what the cards show.
 */
import { computed, onMounted, onUnmounted, ref } from 'vue';

import { INetwork } from 'src/models/network/INetwork';
import { SortNetworks } from 'src/models/network/Utils';
import { refreshEvents } from 'src/utils/Events';
import { PluralizeNoun } from 'src/utils/Linguistics';
import { fetchHost } from 'src/utils/Measurements';
import { useViewOptions } from 'src/utils/ViewOptions';
import { useNetStateStore } from 'src/stores/Net-State-store';

import EventBox from 'src/components/EventBox.vue';
import NetworkHealthCard from 'src/components/NetworkHealthCard.vue';
import PageOptions from 'src/components/PageOptions.vue';

const store = useNetStateStore();

// the machine WTF runs on: every measurement is from it
const host = ref<{ id: string; name: string }>();

// How this page was last viewed: kept in this browser
const pageUserOptions = useViewOptions('Home-Page-User-Options', {
  OnTop: 'Wired' as 'Wired' | 'Wi-Fi',
  Parts: ['lastDay', 'usual', 'graphs', 'traffic'],
  OptionsPinned: false, // its options stay open (PageOptions)
});
const kOnTop_ = [
  { label: 'Wired and internet', value: 'Wired' },
  { label: 'Wi-Fi', value: 'Wi-Fi' },
];
const shownOptions = computed(() => [
  { label: 'The last 24 hours', value: 'lastDay' },
  { label: 'Usual times', value: 'usual' },
  { label: 'Graphs of the last hour', value: 'graphs' },
  { label: "Each device's time", value: 'deviceTimes' },
  {
    label: host.value ? `${host.value.name}'s traffic` : 'Traffic',
    value: 'traffic',
  },
]);

const kRefreshSeconds_ = 15;
let polling: ReturnType<typeof setInterval> | undefined;

onMounted(async () => {
  store.fetchActiveDevicesAtOnce();
  store.fetchAvailableNetworks();
  void refreshEvents();
  polling = setInterval(() => {
    store.fetchActiveDevicesAtOnce();
    store.fetchAvailableNetworks();
    void refreshEvents();
  }, kRefreshSeconds_ * 1000);
  host.value = await fetchHost();
});
onUnmounted(() => clearInterval(polling));

// The networks seen in the last hour, the latest first
const kActiveWithinMS_ = 60 * 60 * 1000;
function isActive_(n: INetwork): boolean {
  const last = n.seen?.upperBound;
  return (
    last !== undefined &&
    Date.now() - new Date(last).getTime() <= kActiveWithinMS_
  );
}
const activeNetworks = computed((): INetwork[] =>
  SortNetworks(store.getAvailableNetworks.filter(isActive_))
);
// A verdict needs a way out: a network with no gateway (e.g. docker's, a VM's host-only one) is left to the Networks page
const shownNetworks = computed(() =>
  activeNetworks.value.filter((n) => (n.gateways ?? []).length > 0)
);
const devicesLoading = computed(
  () =>
    store.getLoading_Devices.numberOfTimesLoaded === 0 ||
    store.getDevices.length < store.rolledUpDeviceIDs.size
);
const otherCount = computed(
  () => activeNetworks.value.length - shownNetworks.value.length
);
</script>

<template>
  <PageOptions v-model:pinned="pageUserOptions.OptionsPinned">
    <template #shown>
      <q-select
        v-model="pageUserOptions.OnTop"
        dense
        options-dense
        :options="kOnTop_"
        label="On top"
        emit-value
        map-options
        style="min-width: 160px"
        dark
        :options-dark="false"
      />
      <q-select
        v-model="pageUserOptions.Parts"
        multiple
        dense
        options-dense
        :options="shownOptions"
        display-value="Parts"
        label="Shown"
        emit-value
        map-options
        style="min-width: 120px"
        dark
        :options-dark="false"
      />
    </template>
  </PageOptions>
  <EventBox :networks="shownNetworks" />
  <q-page padding>
    <div class="row justify-center">
      <div class="col-11">
        <div class="text-h4 text-center q-mb-md">
          Why The Fuck is My Network So Slow?
        </div>

        <div
          v-if="store.getAvailableNetworks.length === 0"
          class="text-center q-my-lg"
        >
          <q-spinner size="md" />
        </div>
        <div
          v-else-if="shownNetworks.length === 0"
          class="text-center text-grey-7 q-my-lg"
        >
          No network with a gateway seen in the last hour
        </div>
        <NetworkHealthCard
          v-for="n in shownNetworks"
          :key="n.id"
          :network="n"
          :devices="store.getDevices"
          :devicesLoading="devicesLoading"
          :host="host"
          :onTop="pageUserOptions.OnTop"
          :shown="pageUserOptions.Parts"
          class="q-mb-md"
        />
        <div v-if="otherCount > 0" class="text-grey-7 q-mb-md">
          And {{ otherCount }} {{ PluralizeNoun('network', otherCount) }} with
          no gateway (e.g. docker's), on the
          <router-link to="/networks">Networks</router-link> page
        </div>
      </div>
    </div>
  </q-page>
</template>
