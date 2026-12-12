<script setup lang="ts">
import {
  onMounted,
  onUnmounted,
  computed,
  ComputedRef,
  nextTick,
  ref,
  Ref,
} from 'vue';
import { useRoute } from 'vue-router';
import { useQuasar } from 'quasar';
import { watch } from 'vue';
import { INetwork } from '../models/network/INetwork';
import { GetNetworkName } from '../models/network/Utils';

import MeasurementsCard from '../components/MeasurementsCard.vue';
import NetworkDetails from '../components/NetworkDetails.vue';
import PageOptions from '../components/PageOptions.vue';

import { useNetStateStore } from '../stores/Net-State-store';
import { useViewOptions } from 'src/utils/ViewOptions';

const $q = useQuasar();
const store = useNetStateStore();

let polling: undefined | NodeJS.Timeout;
const route = useRoute();

const emit = defineEmits(['update:breadcrumbs', 'update:contextMenu']);

onMounted(() => {
  // first time check quickly, then more gradually
  store.fetchNetworks([route.params.id as string]);
  if (polling) {
    clearInterval(polling);
  }
  polling = setInterval(() => {
    store.fetchNetworks([route.params.id as string]);
  }, 15 * 1000);
});

// the router keeps this page when the route moves to another network: fetch that one at once, not at the next poll
watch(
  () => route.params.id,
  (id) => {
    if (typeof id === 'string') {
      store.fetchNetworks([id]);
    }
  }
);

const networkDetails: Ref<any> = ref(null);

onUnmounted(() => {
  clearInterval(polling);
});

let network: ComputedRef<INetwork> = computed(() => {
  return store.getNetwork(route.params.id as string);
});

// The page's tabs: its details, its measurements, its history, and All for the whole page
// (its history then among the details)
type Tab_ = 'details' | 'measurements' | 'history' | 'all';
const kTabs_: { name: Tab_; label: string }[] = [
  { name: 'details', label: 'Details' },
  { name: 'measurements', label: 'Measurements' },
  { name: 'history', label: 'History' },
  { name: 'all', label: 'All' },
];

// What this page last showed, for any network - kept in this browser
const pageUserOptions = useViewOptions('Network-Page-User-Options', {
  Tab: 'details' as Tab_,
  ShowInactiveInterfaces: false,
  OptionsPinned: false, // its options stay open (PageOptions)
});
if (!kTabs_.some((t) => t.name === pageUserOptions.value.Tab)) {
  pageUserOptions.value.Tab = 'details';
}
function shows_(tab: Tab_): boolean {
  return (
    pageUserOptions.value.Tab === tab || pageUserOptions.value.Tab === 'all'
  );
}
const detailsPart = computed(() =>
  pageUserOptions.value.Tab === 'all' ? 'all' : 'details'
);

// an action of the details (its popups are in them): on the Details tab, if this one does not show them
async function onDetails_(action: (details: any) => void) {
  if (!shows_('details')) {
    pageUserOptions.value.Tab = 'details';
    await nextTick();
  }
  action(networkDetails.value);
}
function doEditName() {
  void onDetails_((d) => d?.editName());
}
function doEditNotes() {
  void onDetails_((d) => d?.editNotes());
}

watch(
  () => network.value,
  async (network) => {
    // @todo - check network.names[0] - LENGTH - handle emopty case
    // @todo CODE sharing with predefined routes
    if (network) {
      emit('update:breadcrumbs', [
        { text: 'Home', href: '/#/' },
        { text: 'Networks', href: '/#/networks' },
        { text: network.names[0].name, disabled: true },
      ]);
      emit('update:contextMenu', [
        { name: 'Edit Network Name', enabled: true, onClick: doEditName },
        { name: 'Edit Network Notes', enabled: true, onClick: doEditNotes },
      ]);
    }
  },
  { immediate: true }
);
</script>

<template>
  <PageOptions v-model:pinned="pageUserOptions.OptionsPinned">
    <template #shown>
      <q-checkbox
        dense
        v-model="pageUserOptions.ShowInactiveInterfaces"
        label="Show Inactive Network Interfaces"
      />
    </template>
  </PageOptions>
  <q-page padding class="justify-center row content-start">
    <q-tabs
      v-model="pageUserOptions.Tab"
      dense
      no-caps
      align="left"
      active-color="primary"
      indicator-color="primary"
      class="col-11 text-grey-8"
    >
      <q-tab
        v-for="t in kTabs_"
        :key="t.name"
        :name="t.name"
        :label="t.label"
      />
    </q-tabs>
    <q-separator class="col-11 tabsSeparator" />
    <q-card v-if="shows_('details')" class="pageCard col-11">
      <q-card-section class="text-subtitle2" style="padding-bottom: 0">
        Network
        {{
          network == null ? 'loading...' : '"' + GetNetworkName(network) + '"'
        }}
      </q-card-section>
      <q-card-section style="margin-top: 0">
        <NetworkDetails
          ref="networkDetails"
          :network="network"
          v-if="network"
          :part="detailsPart"
          :showExtraDetails="true"
          :showInactiveInterfaces="pageUserOptions.ShowInactiveInterfaces"
          :allowEdit="true"
        />
      </q-card-section>
    </q-card>
    <MeasurementsCard
      v-if="network && shows_('measurements')"
      class="col-11"
      :class="{ 'q-mt-md': shows_('details') }"
      :of="{ network: network.id }"
    />
    <q-card v-if="pageUserOptions.Tab === 'history'" class="pageCard col-11">
      <q-card-section class="text-subtitle2" style="padding-bottom: 0">
        History of
        {{
          network == null ? 'loading...' : '"' + GetNetworkName(network) + '"'
        }}
      </q-card-section>
      <q-card-section style="margin-top: 0">
        <NetworkDetails
          :network="network"
          v-if="network"
          part="history"
          :showExtraDetails="true"
        />
      </q-card-section>
    </q-card>
  </q-page>
</template>

<style scoped lang="scss">
.tabsSeparator {
  margin-bottom: 1.2em;
}
</style>
