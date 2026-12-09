<script setup lang="ts">
import { onMounted, onUnmounted, computed, ComputedRef } from 'vue';
import { useRoute } from 'vue-router';
import { useQuasar } from 'quasar';
import { watch } from 'vue';
import { IDevice } from '../models/device/IDevice';
import { INetworkInterface } from '../models/network/INetworkInterface';

import NetworkInterfaceDetails from '../components/NetworkInterfaceDetails.vue';

import { useNetStateStore } from '../stores/Net-State-store';
import { useViewOptions } from 'src/utils/ViewOptions';

const $q = useQuasar();
const store = useNetStateStore();

let polling: undefined | NodeJS.Timeout;
const route = useRoute();

const emit = defineEmits(['update:breadcrumbs']);

onMounted(() => {
  // first time check quickly, then more gradually
  doFetches_();
  if (polling) {
    clearInterval(polling);
  }
  polling = setInterval(() => {
    doFetches_();
  }, 15 * 1000);
});

onUnmounted(() => {
  clearInterval(polling);
});

// The page's tabs: its details, its history, and All for the whole page
// (its history then among the details)
type Tab_ = 'details' | 'history' | 'all';
const kTabs_: { name: Tab_; label: string }[] = [
  { name: 'details', label: 'Details' },
  { name: 'history', label: 'History' },
  { name: 'all', label: 'All' },
];

// What this page last showed, for any network interface - kept in this browser
const pageUserOptions = useViewOptions('Network-Interface-Page-User-Options', {
  Tab: 'details' as Tab_,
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

let networkInterface: ComputedRef<INetworkInterface | undefined> = computed(
  () => {
    return store.getNetworkInterface(route.params.id as string);
  }
);
let owningDeviceID: ComputedRef<string | undefined> = computed(() => {
  if (networkInterface.value && networkInterface.value.attachedToDevices) {
    return networkInterface.value.attachedToDevices[0]; // @todo consider how to handle if more than one - zero sb undefined
  }
  return undefined;
});
let owningDevice: ComputedRef<IDevice | undefined> = computed(() => {
  if (owningDeviceID.value) {
    return store.getDevice(owningDeviceID.value);
  }
  return undefined;
});
function doFetches_() {
  store.fetchNetworkInterfaces([route.params.id as string]);
  if (owningDeviceID.value) {
    store.fetchDevice(owningDeviceID.value);
  }
}

watch(
  () => networkInterface.value,
  async (networkInterface) => {
    if (owningDevice.value == null) {
      doFetches_(); // first time didn't know device to fetch, so refetch...
    }
    if (networkInterface) {
      emit('update:breadcrumbs', [
        { text: 'Home', href: '/#/' },
        { text: 'Network Interfaces' },
        { text: networkInterface.friendlyName, disabled: true },
      ]);
    }
  },
  { immediate: true }
);
</script>

<template>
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
        Network Interface
        {{
          networkInterface == null
            ? 'loading...'
            : '"' + networkInterface.friendlyName + '"'
        }}
      </q-card-section>
      <q-card-section style="margin-top: 0">
        <NetworkInterfaceDetails
          :networkInterface="networkInterface"
          v-if="networkInterface"
          :part="detailsPart"
          :showExtraDetails="true"
        />
      </q-card-section>
    </q-card>
    <q-card v-if="pageUserOptions.Tab === 'history'" class="pageCard col-11">
      <q-card-section class="text-subtitle2" style="padding-bottom: 0">
        History of
        {{
          networkInterface == null
            ? 'loading...'
            : '"' + networkInterface.friendlyName + '"'
        }}
      </q-card-section>
      <q-card-section style="margin-top: 0">
        <NetworkInterfaceDetails
          :networkInterface="networkInterface"
          v-if="networkInterface"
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
