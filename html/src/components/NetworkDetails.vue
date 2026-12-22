<script setup lang="ts">
import { onMounted, onUnmounted, computed, ComputedRef, PropType, ref, watch } from "vue";
import { Notify } from "quasar";
import JsonViewer from "vue-json-viewer";

import { IDevice } from "src/models/device/IDevice";
import { IHistoryColumn } from "src/models/common/IHistoryRow";
import {
  fetchNetworkHistory,
  patchNetworkUserProps_name,
  patchNetworkUserProps_notes,
} from "src/proxy/API";
import {
  FormatLocation,
  GetDeviceIDsInNetwork,
  GetDevicesForNetworkLink,
  GetNetworkCIDRs,
  FormatIDateTimeRange,
  FormatIdentifiedBy,
  IsIdentifiedWithoutGatewayHardwareAddress,
  kIdentifiedWithoutGatewayHardwareAddress,
} from "src/models/network/Utils";
import { PluralizeNoun } from "src/utils/Linguistics";

import { useNetStateStore } from "src/stores/Net-State-store";
import { INetwork, INetworkHistoryRow } from "src/models/network/INetwork";

// Components
import HistoryTable from "../components/HistoryTable.vue";
import Link2DetailsPage from "../components/Link2DetailsPage.vue";
import NetworkInterfacesDetails from "../components/NetworkInterfacesDetails.vue";
import PopupEditTextField from "../components/PopupEditTextField.vue";


const store = useNetStateStore();

const props = defineProps({
  // Allow specify EITHER network or networkId, but not both, and not neither
  network: { type: Object, required: false }, // Must be INetwork - in Vue 3.3 - https://github.com/vuejs/core/issues/4294
  networkId: { type: String, required: false },
  includeLinkToDetailsPage: { type: Boolean, required: false, default: false },
  showExtraDetails: { type: Boolean, required: false, default: false },
  showInactiveInterfaces: { type: Boolean, required: false, default: true },
  allowEdit: { type: Boolean, required: false, default: false },
  // which part to show: all of it, the details without the history, or the history alone (with showExtraDetails)
  part: {
    type: String as PropType<"all" | "details" | "history">,
    required: false,
    default: "all",
  },
});

// whether this shows the history - so fetches it
const showsHistory_ = computed(
  () => props.showExtraDetails && props.part !== "details"
);

// const emit = defineEmits(["update:userOverrides"]);

let polling: undefined | NodeJS.Timeout;

let allDevices: ComputedRef<IDevice[]> = computed(() => store.getDevices);

let currentNetwork = computed<INetwork | undefined>(
  // cast as INetwork no longer needed once we fix declation of props.network
  () => (props.network as INetwork) || store.getNetwork(props.networkId)
);

let defaultDisplayedNameForPopup_ = computed<string>(() => {
  if (
    currentNetwork.value?.userOverrides?.name &&
    currentNetwork.value?.names?.length > 1
  ) {
    return currentNetwork.value.names[1].name;
  } else if (
    currentNetwork.value?.names?.length &&
    currentNetwork.value?.names?.length > 0
  ) {
    return currentNetwork.value.names[0].name;
  }
  return "";
});

function doFetches() {
  if (props.network === undefined && props.networkId) {
    store.fetchNetworks([props.networkId]);
  }
  store.fetchActiveDevices();
  if (currentNetwork.value != null && showsHistory_.value) {
    fetchHistory_(currentNetwork.value.id);
  }
}

// what tells whether it is host-internal
watch(currentNetwork, (n) => n && store.fetchMissingInterfacesOf([n]), {
  immediate: true,
});

// the network's history (shown with the extra details): the snapshots rolled into it
const history = ref<INetworkHistoryRow[] | undefined>();

async function fetchHistory_(id: string) {
  try {
    const rows = await fetchNetworkHistory(id);
    if (id === currentNetwork.value?.id) {
      history.value = rows;
      store.fetchNetworkInterfaces([
        ...new Set(rows.flatMap((r) => r.attachedInterfaces)),
      ]);
    }
  } catch {
    // fetchNetworkHistory has logged it
  }
}

watch(
  () => (showsHistory_.value ? currentNetwork.value?.id : undefined),
  (id) => {
    history.value = undefined;
    if (id) {
      fetchHistory_(id);
    }
  },
  { immediate: true }
);

function textItems_(a?: string[]) {
  return (a ?? []).map((t) => ({ text: t }));
}

const historyColumns_: IHistoryColumn<INetworkHistoryRow>[] = [
  {
    label: "Name",
    cell: (r) => (r.names.length > 0 ? [{ text: r.names[0].name }] : []),
  },
  { label: "Address Ranges", cell: (r) => textItems_(r.networkAddresses) },
  { label: "Gateways", cell: (r) => textItems_(r.gateways) },
  {
    label: "Gateway Hardware Addresses",
    cell: (r) => textItems_(r.gatewayHardwareAddresses),
  },
  { label: "External Addresses", cell: (r) => textItems_(r.externalAddresses) },
  {
    label: "Interfaces",
    cell: (r) =>
      r.attachedInterfaces.map((id) => ({
        text: store.getNetworkInterface(id)?.friendlyName ?? id,
        link: "/#/network-interface/" + id,
      })),
  },
];

const editNamePopup = ref(null);
const editNotesPopup = ref(null);

async function editName(): Promise<void> {
  editNamePopup.value.startEdit();
}
async function editNotes(): Promise<void> {
  editNotesPopup.value.startEdit();
}

defineExpose({
  editName,
  editNotes,
});

onMounted(() => {
  // first time check immediately, then more gradually for updates
  doFetches();
  if (polling) {
    clearInterval(polling);
  }
  polling = setInterval(() => {
    doFetches();
  }, 15 * 1000);
});

onUnmounted(() => {
  clearInterval(polling);
});

async function notifyOfNetworkNameEdit_(v: any) {
  if (currentNetwork.value?.id) {
    try {
      await patchNetworkUserProps_name(currentNetwork.value?.id, v);
      store.fetchNetworks([currentNetwork.value?.id]);
      Notify.create("updated");
    } catch (e) {
      Notify.create(`Failed updating network name: ${e.message}!`);
    }
  }
}
async function notifyOfNetworkNotesEdit_(v: any) {
  if (currentNetwork.value?.id) {
    try {
      await patchNetworkUserProps_notes(currentNetwork.value?.id, v);
      store.fetchNetworks([currentNetwork.value?.id]);
      Notify.create("updated");
    } catch (e) {
      Notify.create(`Failed updating network notes: ${e.message}!`);
    }
  }
}

function validateNetworkName_(v: any) {
  if (v) {
    return v.length >= 1;
  } else {
    return v === null; // allow null - meaning set to null, but undefined just means user made no changes
  }
}

const aliases = computed<string[] | undefined>(() => {
  return currentNetwork.value?.names?.map((m) => m.name).slice(1);
});
</script>

<template>
  <div v-if="currentNetwork && props.part !== 'history'" class="q-pa-sm">
    <Link2DetailsPage
      :link="'/#/network/' + currentNetwork.id"
      v-if="props.includeLinkToDetailsPage"
      style="padding-top: 5px; float: right"
    />
    <div class="row">
      <div class="col-3">Name</div>
      <div class="col">
        <span>{{
          currentNetwork.names.length > 0 ? currentNetwork.names[0].name : ""
        }}</span>
        <q-icon dense dark size="xs" name="edit" v-if="props.allowEdit" />
        <PopupEditTextField
          ref="editNamePopup"
          v-if="props.allowEdit"
          :defaultValue="defaultDisplayedNameForPopup_"
          :initialValue="currentNetwork?.userOverrides?.name"
          @update:userSetValue="notifyOfNetworkNameEdit_"
          :validator="validateNetworkName_"
          validateFailedMsg="More than 1 chars required"
          thingBeingEdited="Network Name"
        />
      </div>
    </div>
    <div class="row" v-if="aliases && aliases.length > 1">
      <div class="col-3">
        {{ PluralizeNoun("Alias", aliases.length) }}
      </div>
      <div class="col">
        {{ aliases.join(", ") }}
      </div>
    </div>
    <div class="row">
      <div class="col-3">ID</div>
      <div class="col">
        {{ currentNetwork.id }}
      </div>
    </div>
    <div class="row" v-if="currentNetwork.seen">
      <div class="col-3">Seen</div>
      <div class="col">
        {{ FormatIDateTimeRange(currentNetwork.seen) }}
      </div>
    </div>
    <div class="row" v-if="props.allowEdit || currentNetwork?.userOverrides?.notes">
      <div class="col-3">Notes</div>
      <div class="col">
        <span>{{ currentNetwork?.userOverrides?.notes }}</span>
        <q-icon dense dark size="xs" name="edit" v-if="props.allowEdit" />
        <PopupEditTextField
          ref="editNotesPopup"
          v-if="props.allowEdit"
          defaultValue=""
          :initialValue="currentNetwork?.userOverrides?.notes"
          @update:userSetValue="notifyOfNetworkNotesEdit_"
          thingBeingEdited="Notes"
        />
      </div>
    </div>
    <div class="row">
      <div class="col-3">
        {{ PluralizeNoun("CIDR", currentNetwork.networkAddresses.length) }}
      </div>
      <div class="col">{{ GetNetworkCIDRs(currentNetwork) }}</div>
    </div>
    <div class="row" v-if="currentNetwork.geographicLocation">
      <div class="col-3">Geographic Location</div>
      <div class="col">
        {{ FormatLocation(currentNetwork.geographicLocation) ?? "?" }}
      </div>
    </div>
    <div class="row" v-if="currentNetwork.internetServiceProvider">
      <div class="col-3">Internet Service Provider</div>
      <div class="col">{{ currentNetwork.internetServiceProvider.name }}</div>
    </div>
    <div class="row">
      <div class="col-3">
        {{
          PluralizeNoun(
            "Device",
            GetDeviceIDsInNetwork(currentNetwork, allDevices).length
          )
        }}
      </div>
      <div class="col">
        <a :href="GetDevicesForNetworkLink(currentNetwork.id)">{{
          GetDeviceIDsInNetwork(currentNetwork, allDevices).length
        }}</a>
      </div>
    </div>
    <div
      class="row"
      v-if="currentNetwork.externalAddresses && currentNetwork.externalAddresses.length"
    >
      <div class="col-3">
        External IP
        {{ PluralizeNoun("Address", currentNetwork.externalAddresses.length) }}
      </div>
      <div class="col">{{ currentNetwork.externalAddresses.join(", ") }}</div>
    </div>
    <div
      class="row"
      v-if="
        (currentNetwork.gateways && currentNetwork.gateways.length) ||
        (currentNetwork.gatewayHardwareAddresses &&
          currentNetwork.gatewayHardwareAddresses.length)
      "
    >
      <div class="col-3">
        Gateway (IP/Hardware)
        {{
          PluralizeNoun(
            "Address",
            Math.max(
              currentNetwork.gateways?.length,
              currentNetwork.gatewayHardwareAddresses?.length
            )
          )
        }}
      </div>
      <div class="col">
        {{ currentNetwork.gateways?.join(", ") }} /
        {{ currentNetwork.gatewayHardwareAddresses?.join(", ") }}
      </div>
    </div>
    <div class="row" v-if="store.isHostInternalNetwork(currentNetwork.id)">
      <div class="col-3">Host-Internal</div>
      <div class="col">Yes: inside one computer, as docker's networks and a virtual machine's host-only network are</div>
    </div>
    <div class="row" v-if="currentNetwork.identifiedBy">
      <div class="col-3">Identified By</div>
      <div class="col">
        <span v-if="IsIdentifiedWithoutGatewayHardwareAddress(currentNetwork)">
          <q-icon name="mdi-alert-outline" color="warning" size="xs" />
          {{ FormatIdentifiedBy(currentNetwork) }}.
          {{ kIdentifiedWithoutGatewayHardwareAddress }}.
        </span>
        <span v-else>{{ FormatIdentifiedBy(currentNetwork) }}</span>
      </div>
    </div>
    <div class="row" v-if="currentNetwork.DNSServers && currentNetwork.DNSServers.length">
      <div class="col-3">
        {{ PluralizeNoun("DNS Server", currentNetwork.DNSServers.length) }}
      </div>
      <div class="col">{{ currentNetwork.DNSServers.join(", ") }}</div>
    </div>
    <div class="row" v-if="showsHistory_ && history && history.length">
      <div class="col-3">History</div>
      <div class="col">
        <HistoryTable :rows="history" :columns="historyColumns_" />
      </div>
    </div>
    <div class="row" v-if="currentNetwork.attachedInterfaces && props.showExtraDetails">
      <div class="col-3">
        Attached Network
        {{ PluralizeNoun("Interface", currentNetwork.attachedInterfaces.length) }}
      </div>
      <div class="col">
        <NetworkInterfacesDetails
          :network-interface-ids="currentNetwork.attachedInterfaces"
          :showInactiveInterfaces="props.showInactiveInterfaces"
        />
      </div>
    </div>
    <div class="row" v-if="currentNetwork.userOverrides && props.showExtraDetails">
      <div class="col-3">USEROVERRIDES</div>
      <div class="col">
        <json-viewer
          :value="currentNetwork.userOverrides"
          :expand-depth="0"
          copyable
          sort
          class="debugInfoJSONViewers"
        />
      </div>
    </div>
    <div class="row" v-if="currentNetwork.debugProps && props.showExtraDetails">
      <div class="col-3">DEBUG INFO</div>
      <div class="col">
        <JsonViewer
          :value="currentNetwork.debugProps"
          :expand-depth="0"
          copyable
          sort
          class="debugInfoJSONViewers"
        />
      </div>
    </div>
  </div>
  <div v-else-if="currentNetwork && props.part === 'history'" class="q-pa-sm">
    <HistoryTable
      v-if="history?.length"
      :rows="history"
      :columns="historyColumns_"
    />
    <div v-else-if="history" class="text-grey-8">No history.</div>
    <div v-else class="row justify-center q-pa-md">
      <q-spinner size="2em" />
    </div>
  </div>
</template>
