<script setup lang="ts">
import { watch, onMounted, onUnmounted, computed, ComputedRef, nextTick, ref, Ref } from "vue";
import { useRoute } from "vue-router";

import { IDevice } from "../models/device/IDevice";
import { useQuasar } from "quasar";

// Components
import DeviceDetails from "../components/DeviceDetails.vue";
import MeasurementsCard from "../components/MeasurementsCard.vue";
import PageOptions from "../components/PageOptions.vue";

import { useNetStateStore } from "../stores/Net-State-store";
import { useViewOptions } from "src/utils/ViewOptions";

const $q = useQuasar();
const store = useNetStateStore();

const props = defineProps({
  selectedNetworkink: { type: String, required: false, default: null },
});

let polling: undefined | NodeJS.Timeout;

const emit = defineEmits(["update:breadcrumbs", "update:contextMenu"]);

const kRefreshFrequencyInSeconds_: number = 15;

let deviceDetailsComponent: any = null;

onMounted(() => {
  // first time check quickly, then more gradually
  store.fetchDevice(route.params.id as string);
  store.fetchAvailableNetworks();
  if (polling) {
    clearInterval(polling);
  }
  polling = setInterval(() => {
    store.fetchDevice(route.params.id as string);
    store.fetchAvailableNetworks();
  }, kRefreshFrequencyInSeconds_ * 1000);
});

onUnmounted(() => {
  clearInterval(polling);
});

const route = useRoute();

// the router keeps this page when the route moves to another device: fetch that one at once, not at the next poll
watch(
  () => route.params.id,
  (id) => {
    if (typeof id === "string") {
      store.fetchDevice(id);
    }
  }
);

let device: ComputedRef<IDevice | null> = computed(() => {
  return store.getDevice(route.params.id as string);
});

// an action of the details (its popups are in them): on the Details tab, if this one does not show them
async function onDetails_(action: (details: any) => void) {
  if (!shows_("details")) {
    pageUserOptions.value.Tab = "details";
    await nextTick();
  }
  action(deviceDetails.value);
}
function doInspect() {
  void onDetails_((d) => d?.inspectDevice());
}
function doEditName() {
  void onDetails_((d) => d?.editName());
}
function doEditNotes() {
  void onDetails_((d) => d?.editNotes());
}

watch(
  () => device.value,
  async (device) => {
    // @todo CODE sharing with predefined routes
    if (device) {
      emit("update:breadcrumbs", [
        { text: "Home", href: "/#/" },
        { text: "Devices", href: "/#/devices" },
        { text: device.names[0].name, disabled: true },
      ]);
      emit("update:contextMenu", [
        { name: "Edit Device Name", enabled: true, onClick: doEditName },
        {
          name: "Edit Device Notes",
          enabled: true,
          onClick: doEditNotes,
          dividerAfter: true,
        },
        { name: "Inspect this device", enabled: true, onClick: doInspect },
      ]);
    }
  },
  { immediate: true }
);

const deviceDetails: Ref<any> = ref(null);

// The page's tabs: its details, its measurements, its history, and All for the whole page
// (its history then among the details)
type Tab_ = "details" | "measurements" | "history" | "all";
const kTabs_: { name: Tab_; label: string }[] = [
  { name: "details", label: "Details" },
  { name: "measurements", label: "Measurements" },
  { name: "history", label: "History" },
  { name: "all", label: "All" },
];

// What this page last showed, for any device - kept in this browser
const pageUserOptions = useViewOptions("Device-Page-User-Options", {
  ShowOldNetworks: false,
  ShowInactiveInterfaces: false,
  ShowSeenDetails: false,
  Tab: "details" as Tab_,
  OptionsPinned: false, // its options stay open (PageOptions)
});
if (!kTabs_.some((t) => t.name === pageUserOptions.value.Tab)) {
  pageUserOptions.value.Tab = "details";
}
function shows_(tab: Tab_): boolean {
  return (
    pageUserOptions.value.Tab === tab || pageUserOptions.value.Tab === "all"
  );
}
const detailsPart = computed(() =>
  pageUserOptions.value.Tab === "all" ? "all" : "details"
);
</script>

<template>
  <!-- how the device's details are shown: what they hide by default is not "filtered" - the reminder would be there
    for nearly every device -->
  <PageOptions v-model:pinned="pageUserOptions.OptionsPinned">
    <template #shown>
      <q-checkbox
        dense
        v-model="pageUserOptions.ShowOldNetworks"
        label="Show Old Networks"
      />
      <q-checkbox
        dense
        v-model="pageUserOptions.ShowInactiveInterfaces"
        label="Show Inactive Network Interfaces"
      />
      <q-checkbox
        dense
        v-model="pageUserOptions.ShowSeenDetails"
        label="Show Seen Details"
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
        Device Details for
        {{ device == null ? "loading..." : '"' + device.name + '"' }}
      </q-card-section>
      <q-card-section>
        <DeviceDetails
          ref="deviceDetails"
          v-if="device"
          :device="device"
          :part="detailsPart"
          :showExtraDetails="true"
          :allowEdit="true"
          :showOldNetworks="pageUserOptions.ShowOldNetworks"
          :showInactiveInterfaces="pageUserOptions.ShowInactiveInterfaces"
          :showSeenDetails="pageUserOptions.ShowSeenDetails"
        />
      </q-card-section>
    </q-card>
    <MeasurementsCard
      v-if="device && shows_('measurements')"
      class="col-11"
      :class="{ 'q-mt-md': shows_('details') }"
      :of="{ device: device.id }"
    />
    <q-card v-if="pageUserOptions.Tab === 'history'" class="pageCard col-11">
      <q-card-section class="text-subtitle2" style="padding-bottom: 0">
        History of
        {{ device == null ? "loading..." : '"' + device.name + '"' }}
      </q-card-section>
      <q-card-section>
        <DeviceDetails
          v-if="device"
          :device="device"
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
