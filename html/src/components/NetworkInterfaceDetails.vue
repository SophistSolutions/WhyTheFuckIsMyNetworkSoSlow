<script setup lang="ts">
import { onMounted, onUnmounted, computed, ref, watch } from 'vue';

import JsonViewer from 'vue-json-viewer';

import { IHistoryColumn } from '../models/common/IHistoryRow';
import {
  INetworkInterface,
  INetworkInterfaceHistoryRow,
} from '../models/network/INetworkInterface';

import { FormatIDateTimeRange, FormatBaudRate } from '../models/network/Utils';

import { fetchNetworkInterfaceHistory } from '../proxy/API';

import { PluralizeNoun } from 'src/utils/Linguistics';

import HistoryTable from '../components/HistoryTable.vue';
import ReadOnlyTextWithHover from '../components/ReadOnlyTextWithHover.vue';

import { useNetStateStore } from '../stores/Net-State-store';

const store = useNetStateStore();

interface Props {
  // EITHER networkInterface or networkInterfaceId - EXCLUSIVE and ONE required
  networkInterface?: INetworkInterface;
  networkInterfaceId?: string;
  includeLinkToDetailsPage?: boolean;
  showExtraDetails?: boolean;
  showInactiveInterfaces?: boolean;
  // which part to show: all of it, the details without the history, or the history alone (with showExtraDetails)
  part?: 'all' | 'details' | 'history';
}
const props = withDefaults(defineProps<Props>(), {
  includeLinkToDetailsPage: false,
  showExtraDetails: false,
  showInactiveInterfaces: true,
  part: 'all',
});

// whether this shows the history - so fetches it
const showsHistory_ = computed(
  () => props.showExtraDetails && props.part !== 'details'
);

let polling: undefined | NodeJS.Timeout;

let currentNetworkInterface = computed<INetworkInterface | undefined>(
  () =>
    props.networkInterface ??
    store.getNetworkInterface(props.networkInterfaceId as string)
);

function doFetches() {
  if (props.networkInterfaceId) {
    store.fetchNetworkInterfaces([props.networkInterfaceId]);
  }
  if (currentNetworkInterface.value) {
    if (currentNetworkInterface.value.attachedToDevices) {
      store.fetchDevices(currentNetworkInterface.value.attachedToDevices);
    }
    if (showsHistory_.value) {
      fetchHistory_(currentNetworkInterface.value.id);
    }
  }
}

// the interface's history (shown with the extra details): the snapshots rolled into it
const history = ref<INetworkInterfaceHistoryRow[] | undefined>();

async function fetchHistory_(id: string) {
  try {
    const rows = await fetchNetworkInterfaceHistory(id);
    if (id === currentNetworkInterface.value?.id) {
      history.value = rows;
      store.fetchDevices([
        ...new Set(rows.flatMap((r) => r.attachedToDevices ?? [])),
      ]);
    }
  } catch {
    // fetchNetworkInterfaceHistory has logged it
  }
}

watch(
  () => (showsHistory_.value ? currentNetworkInterface.value?.id : undefined),
  (id) => {
    history.value = undefined;
    if (id) {
      fetchHistory_(id);
    }
  },
  { immediate: true }
);

const historyColumns_: IHistoryColumn<INetworkInterfaceHistoryRow>[] = [
  {
    label: 'Name',
    cell: (r) => (r.friendlyName ? [{ text: r.friendlyName }] : []),
  },
  { label: 'Type', cell: (r) => (r.type ? [{ text: r.type }] : []) },
  {
    label: 'Hardware Address',
    cell: (r) => (r.hardwareAddress ? [{ text: r.hardwareAddress }] : []),
  },
  {
    label: 'Description',
    cell: (r) => (r.description ? [{ text: r.description }] : []),
  },
  {
    label: 'Devices',
    cell: (r) =>
      (r.attachedToDevices ?? []).map((id) => ({
        text: store.getDevice(id)?.name ?? id,
        link: '/#/device/' + id,
      })),
  },
];

onMounted(() => {
  // first time check immediately, then more gradually for updates
  doFetches();
  if (polling) {
    clearInterval(polling);
  }
  polling = setInterval(() => {
    doFetches();
  }, 30 * 1000);
});

onUnmounted(() => {
  clearInterval(polling);
});

function getSeenForNetworkInterface(netIFace?: INetworkInterface) {
  if (netIFace && netIFace.attachedToDevices) {
    const deviceIDWithInterface = netIFace.attachedToDevices.find(
      (deviceID: string) => store.getDevice(deviceID)
    );
    if (deviceIDWithInterface) {
      const d = store.getDevice(deviceIDWithInterface);
      if (d && d.seen) {
        return d.seen['Ever'];
      }
    }
  }
  return undefined;
}
function isShown() {
  if (props.showInactiveInterfaces) {
    return true;
  }
  if (!currentNetworkInterface.value) {
    return false; // don't show if nothing loaded yet
  }
  // a rollup's status is its members' now (Running if any is; empty if this machine has none of them now)
  if (!currentNetworkInterface.value.status) {
    return true; // not known
  }
  return currentNetworkInterface.value.status.includes('Running');
}
</script>

<template>
  <div
    v-if="currentNetworkInterface && isShown() && props.part !== 'history'"
    class="q-pa-sm"
  >
    <div class="row" v-if="currentNetworkInterface?.friendlyName">
      <div class="col-3">Friendly Name</div>
      <div class="col">
        {{ currentNetworkInterface.friendlyName }}
      </div>
    </div>
    <div class="row" v-if="currentNetworkInterface?.type">
      <div class="col-3">Type</div>
      <div class="col">{{ currentNetworkInterface.type }}</div>
    </div>
    <div class="row" v-if="currentNetworkInterface?.hostInternal">
      <div class="col-3">Host-Internal</div>
      <div class="col">Yes: its network is inside one computer</div>
    </div>
    <div class="row" v-if="currentNetworkInterface?.description">
      <div class="col-3">Description</div>
      <div class="col">{{ currentNetworkInterface.description }}</div>
    </div>
    <div class="row" v-if="currentNetworkInterface?.platformInterfaceID">
      <div class="col-3">Platform Interface ID</div>
      <div class="col">{{ currentNetworkInterface.platformInterfaceID }}</div>
    </div>
    <div class="row" v-if="currentNetworkInterface?.status">
      <div class="col-3">Status</div>
      <div class="col">
        {{
          currentNetworkInterface.status.length > 0
            ? currentNetworkInterface.status.join(', ')
            : 'Not connected'
        }}
      </div>
    </div>
    <div class="row">
      <div class="col-3">ID</div>
      <div class="col">
        <ReadOnlyTextWithHover
          :message="((props.networkInterfaceId || currentNetworkInterface?.id) as string)"
          :link="
            '/#/network-interface/' +
            (props.networkInterfaceId || currentNetworkInterface?.id)
          "
        />
      </div>
    </div>
    <div class="row" v-if="currentNetworkInterface?.hardwareAddress">
      <div class="col-3">Hardware Address</div>
      <div class="col">{{ currentNetworkInterface.hardwareAddress }}</div>
    </div>
    <div class="row" v-if="currentNetworkInterface">
      <div class="col-3">Seen</div>
      <div class="col">
        {{
          FormatIDateTimeRange(
            getSeenForNetworkInterface(currentNetworkInterface)
          )
        }}
      </div>
    </div>
    <div class="row" v-if="currentNetworkInterface?.boundAddressRanges">
      <div class="col-3">CIDRs</div>
      <div class="col">
        {{ currentNetworkInterface.boundAddressRanges.join(', ') }}
      </div>
    </div>
    <div class="row" v-if="currentNetworkInterface?.boundAddresses">
      <div class="col-3">Bindings</div>
      <div class="col">
        {{ currentNetworkInterface.boundAddresses.join(', ') }}
      </div>
    </div>
    <div
      class="row"
      v-if="
        currentNetworkInterface?.transmitSpeedBaud ||
        currentNetworkInterface?.receiveLinkSpeedBaud
      "
    >
      <div class="col-3">Speed (tx / rx)</div>
      <div class="col">
        {{ FormatBaudRate(currentNetworkInterface.transmitSpeedBaud) }} /
        {{ FormatBaudRate(currentNetworkInterface.receiveLinkSpeedBaud) }}
      </div>
    </div>
    <div class="row" v-if="currentNetworkInterface?.DNSServers">
      <div class="col-3">DNS Servers</div>
      <div class="col">{{ currentNetworkInterface.DNSServers.join(', ') }}</div>
    </div>
    <div class="row" v-if="currentNetworkInterface?.gateways">
      <div class="col-3">Gateways</div>
      <div class="col">{{ currentNetworkInterface.gateways.join(', ') }}</div>
    </div>
    <div
      class="row"
      v-if="
        props.showExtraDetails && currentNetworkInterface?.attachedToDevices
      "
    >
      <div class="col-3">Attached to Device(s)</div>
      <div class="col">
        <span
          v-for="d in currentNetworkInterface.attachedToDevices"
          v-bind:key="d"
          class="aggregatesItem"
        >
          <ReadOnlyTextWithHover :message="d" :link="'/#/device/' + d" />;&nbsp;
        </span>
      </div>
    </div>
    <div class="row" v-if="showsHistory_ && history && history.length">
      <div class="col-3">History</div>
      <div class="col">
        <HistoryTable :rows="history" :columns="historyColumns_" />
      </div>
    </div>
    <div class="row" v-if="currentNetworkInterface?.wirelessInformation">
      <div class="col-3">Wireless</div>
      <div class="col">
        <div class="row wrap">
          <div class="col-4">SSID</div>
          <div>{{ currentNetworkInterface?.wirelessInformation.SSID }}</div>
        </div>
        <div
          class="row wrap"
          v-if="currentNetworkInterface?.wirelessInformation.profileName"
        >
          <div class="col-4">profileName</div>
          <div>
            {{ currentNetworkInterface?.wirelessInformation.profileName }}
          </div>
        </div>
        <div class="row wrap">
          <div class="col-4">State</div>
          <div>{{ currentNetworkInterface?.wirelessInformation.state }}</div>
        </div>
        <div
          class="row wrap"
          v-if="currentNetworkInterface?.wirelessInformation.signalQuality"
        >
          <div class="col-4">Signal Quality</div>
          <div>
            {{ currentNetworkInterface?.wirelessInformation.signalQuality }}
          </div>
        </div>
        <div
          class="row wrap"
          v-if="currentNetworkInterface?.wirelessInformation.MACAddress"
        >
          <div class="col-4">MACAddress</div>
          <div>
            {{ currentNetworkInterface?.wirelessInformation.MACAddress }}
          </div>
        </div>
        <div
          class="row wrap"
          v-if="currentNetworkInterface?.wirelessInformation.authAlgorithm"
        >
          <div class="col-4">Auth Algorithm</div>
          <div>
            {{ currentNetworkInterface?.wirelessInformation.authAlgorithm }}
          </div>
        </div>
        <div
          class="row wrap"
          v-if="currentNetworkInterface?.wirelessInformation.cipher"
        >
          <div class="col-4">Cipher</div>
          <div>{{ currentNetworkInterface?.wirelessInformation.cipher }}</div>
        </div>
        <div
          class="row wrap"
          v-if="currentNetworkInterface?.wirelessInformation.BSSType"
        >
          <div class="col-4">BSSType</div>
          <div>{{ currentNetworkInterface?.wirelessInformation.BSSType }}</div>
        </div>
        <div
          class="row wrap"
          v-if="
            currentNetworkInterface?.wirelessInformation.physicalConnectionType
          "
        >
          <div class="col-4">Physical Connection Type</div>
          <div>
            {{
              currentNetworkInterface?.wirelessInformation
                .physicalConnectionType
            }}
          </div>
        </div>
        <div
          class="row wrap"
          v-if="currentNetworkInterface?.wirelessInformation.securityEnabled"
        >
          <div class="col-4">Security</div>
          <div>
            {{
              currentNetworkInterface?.wirelessInformation.securityEnabled ==
              true
                ? 'enabled'
                : 'disabled'
            }}
          </div>
        </div>
        <div
          class="row wrap"
          v-if="currentNetworkInterface?.wirelessInformation.x8021Enabled"
        >
          <div class="col-4">8021x Enabled</div>
          <div>
            {{ currentNetworkInterface?.wirelessInformation.x8021Enabled }}
          </div>
        </div>
        <div
          class="row wrap"
          v-if="currentNetworkInterface?.wirelessInformation.connectionMode"
        >
          <div class="col-4">Connection Mode</div>
          <div>
            {{ currentNetworkInterface?.wirelessInformation.connectionMode }}
          </div>
        </div>
      </div>
    </div>
    <div
      class="row"
      v-if="currentNetworkInterface?.debugProps && props.showExtraDetails"
    >
      <div class="col-3">DEBUG INFO</div>
      <div class="col">
        <json-viewer
          :value="currentNetworkInterface.debugProps"
          :expand-depth="0"
          copyable
          sort
          class="debugInfoJSONViewers"
        />
      </div>
    </div>
  </div>
  <div
    v-else-if="currentNetworkInterface && props.part === 'history'"
    class="q-pa-sm"
  >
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

<style scoped lang="scss">
.aggregatesItem {
  min-width: 10em;
}
</style>
