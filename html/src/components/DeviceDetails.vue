<script setup lang="ts">
import { onMounted, onUnmounted, Ref, ref, computed, watch } from 'vue';
import { DateTime } from 'luxon';
import JsonViewer from 'vue-json-viewer';
import { Notify } from 'quasar';

import { PluralizeNoun } from 'src/utils/Linguistics';
import {
  DeviceConnection,
  IDevice,
  IDeviceHistoryRow,
  INetworkAttachmentInfo,
} from 'src/models/device/IDevice';
import { IHistoryColumn } from 'src/models/common/IHistoryRow';
import {
  ComputeServiceTypeIconURL,
  DeviceTypeLabel,
  IsProbablyPhoneOrTablet,
  kProbablyPhoneOrTablet,
} from 'src/models/device/Utils';
import {
  GetNetworkLink,
  GetNetworkName,
  GetServices,
  SortNetworks,
  FormatIDateTimeRange,
  IsHostInternalDevice,
} from 'src/models/network/Utils';
import * as proxyAPI from 'src/proxy/API';
import {
  IMeasuredNetwork,
  guessConnection,
  kJustStartedMS,
  measuringFor,
} from 'src/utils/Health';
import { fetchHost } from 'src/utils/Measurements';

import { useNetStateStore } from 'src/stores/Net-State-store';
import { INetwork } from 'src/models/network/INetwork';

import {
  patchDeviceUserProps_name,
  patchDeviceUserProps_notes,
  patchDeviceUserProps_connection,
  patchDeviceUserProps_tags,
  patchDeviceUserProps_watch,
} from 'src/proxy/API';

// Components
import ReadOnlyTextWithHover from 'src/components/ReadOnlyTextWithHover.vue';
import Link2DetailsPage from 'src/components/Link2DetailsPage.vue';
import NetworkInterfacesDetails from 'src/components/NetworkInterfacesDetails.vue';
import PopupEditTextField from 'src/components/PopupEditTextField.vue';
import PopupEditTagsListField from 'src/components/PopupEditTagsListField.vue';
import HistoryTable from 'src/components/HistoryTable.vue';

const store = useNetStateStore();

interface Props {
  // EITHER device or deviceId - EXCLUSIVE and ONE required
  device?: IDevice;
  deviceId?: string;
  includeLinkToDetailsPage?: boolean;
  showExtraDetails?: boolean;
  showOldNetworks?: boolean;
  showInactiveInterfaces?: boolean;
  showSeenDetails?: boolean;
  allowEdit?: boolean;
  // which part to show: all of it, the details without the history, or the history alone (with showExtraDetails)
  part?: 'all' | 'details' | 'history';
}
const props = withDefaults(defineProps<Props>(), {
  includeLinkToDetailsPage: false,
  showExtraDetails: false,
  showOldNetworks: false,
  showInactiveInterfaces: true,
  showSeenDetails: false,
  allowEdit: false,
  part: 'all',
});

// whether this shows the history - so fetches it
const showsHistory_ = computed(
  () => props.showExtraDetails && props.part !== 'details'
);

let polling: undefined | NodeJS.Timeout;
const isInspecting: Ref<boolean> = ref(false);

let defaultDisplayedNameForPopup_ = computed<string>(() => {
  if (
    currentDevice.value?.userOverrides?.name &&
    currentDevice.value?.names?.length > 1
  ) {
    return currentDevice.value.names[1].name;
  } else if (
    currentDevice.value?.names?.length &&
    currentDevice.value?.names?.length > 0
  ) {
    return currentDevice.value.names[0].name;
  }
  return '';
});

function localNetworkAddresses(): string[] {
  const addresses: string[] = [];
  if (currentDevice.value) {
    Object.entries(currentDevice.value.attachedNetworks).forEach((element) => {
      element[1].localAddresses.forEach((e: string) => addresses.push(e));
    });
  }
  return addresses.filter(
    (value, index, self) => self.indexOf(value) === index
  );
}

function doFetches() {
  if (!props.device) {
    store.fetchDevice(props.deviceId as string);
  }
  if (currentDevice.value) {
    store.fetchNetworks(Object.keys(currentDevice.value.attachedNetworks));
    if (showsHistory_.value) {
      fetchHistory_(currentDevice.value.id);
    }
  }
}

onMounted(() => {
  doFetches();
  // first time check immediately, then more gradually for updates
  if (polling) {
    clearInterval(polling);
  }
  polling = setInterval(() => {
    doFetches();
  }, 15 * 1000);
});

const editNamePopup = ref(null);
const editNotesPopup = ref(null);
const editTagsPopup = ref(null);

onUnmounted(() => {
  clearInterval(polling);
});

async function notifyOfDeviceNameEdit_(v: string | null) {
  if (currentDevice.value?.id) {
    try {
      await patchDeviceUserProps_name(currentDevice.value?.id, v);
      void store.refetchDevice(currentDevice.value?.id);
      Notify.create('updated');
    } catch (e) {
      Notify.create(`Failed updating device name: ${(e as any)?.message}!`);
    }
  }
}

async function notifyOfDeviceNotesEdit_(v: string | null) {
  if (currentDevice.value?.id) {
    try {
      await patchDeviceUserProps_notes(currentDevice.value?.id, v);
      void store.refetchDevice(currentDevice.value?.id);
      Notify.create('updated');
    } catch (e) {
      Notify.create(`Failed updating device notes: ${(e as any)?.message}!`);
    }
  }
}

async function notifyOfDeviceTagsEdit_(v: string[] | null) {
  if (currentDevice.value?.id) {
    try {
      await patchDeviceUserProps_tags(currentDevice.value?.id, v);
      void store.refetchDevice(currentDevice.value?.id);
      Notify.create('updated');
    } catch (e) {
      Notify.create(`Failed updating device tags: ${(e as any)?.message}!`);
    }
  }
}

async function notifyOfDeviceWatchEdit_(v: boolean) {
  if (currentDevice.value?.id) {
    watchPending.value = v;
    try {
      await patchDeviceUserProps_watch(currentDevice.value?.id, v);
      void store.refetchDevice(currentDevice.value?.id);
      Notify.create(v ? 'watched: probed from the next burst' : 'no longer watched');
    } catch (e) {
      watchPending.value = undefined;
      Notify.create(`Failed updating device watch: ${(e as any)?.message}!`);
    }
  }
}

// How the device is on the network, as the user says - for where WTF guesses wrong
const kConnections_: { label: string; value: DeviceConnection | null }[] = [
  { label: 'Let WTF guess', value: null },
  { label: 'Wired', value: 'Wired' },
  { label: 'Wi-Fi', value: 'Wi-Fi' },
  { label: 'Both', value: 'Both' },
  { label: 'Access point', value: 'Access-Point' },
];
async function notifyOfDeviceConnectionEdit_(v: DeviceConnection | null) {
  if (currentDevice.value?.id) {
    connectionPending.value = v;
    try {
      await patchDeviceUserProps_connection(currentDevice.value?.id, v);
      void store.refetchDevice(currentDevice.value?.id);
      Notify.create('updated');
    } catch (e) {
      connectionPending.value = undefined;
      Notify.create(
        `Failed updating device connection: ${(e as any)?.message}!`
      );
    }
  }
}

function validateDeviceName_(v: any) {
  if (v) {
    return v.length >= 1;
  } else {
    return v === null; // allow null - meaning set to null, but undefined just means user made no changes
  }
}

// Learn what can be learned of it now: its pings, then its ports. That can take a minute or two, so what is found shows as
// it comes
async function inspectDevice(): Promise<void> {
  const id = currentDevice.value?.id;
  if (id === undefined || isInspecting.value) {
    return;
  }
  isInspecting.value = true;
  const showing = setInterval(() => void store.refetchDevice(id), 5000);
  try {
    if (!(await proxyAPI.rescanDevice(id))) {
      Notify.create(
        'Nothing to inspect: WTF has not seen this device since it started'
      );
    }
    await store.refetchDevice(id);
  } catch (e) {
    Notify.create(`Failed inspecting device: ${(e as any)?.message}!`);
  } finally {
    clearInterval(showing);
    isInspecting.value = false;
  }
}
async function editName(): Promise<void> {
  editNamePopup.value?.startEdit();
}
async function editNotes(): Promise<void> {
  editNotesPopup.value?.startEdit();
}
async function editTags(): Promise<void> {
  editTagsPopup.value?.startEdit();
}

defineExpose({
  inspectDevice,
  editName,
  editNotes,
  editTags,
});

const currentDevice = computed<IDevice | undefined>(
  () => props.device ?? store.getDevice(props.deviceId as string)
);

// The Watch switch: while a change to it is on its way, its new value - until the device fetched says the same
const watchPending = ref<boolean | undefined>();
const watched = computed(() => watchPending.value ?? currentDevice.value?.userOverrides?.watch ?? false);
watch(
  () => currentDevice.value?.userOverrides?.watch ?? false,
  (w) => {
    if (w === watchPending.value) {
      watchPending.value = undefined;
    }
  }
);

// The Connection buttons, likewise (null: WTF guesses)
const connectionPending = ref<DeviceConnection | null | undefined>();
const connection = computed(() =>
  connectionPending.value !== undefined
    ? connectionPending.value
    : currentDevice.value?.userOverrides?.connection ?? null
);
watch(
  () => currentDevice.value?.userOverrides?.connection ?? null,
  (c) => {
    if (c === connectionPending.value) {
      connectionPending.value = undefined;
    }
  }
);

// What WTF makes of its connection by itself, and why: told beside the buttons, or in their place where it is not edited
const measuredNetworks_ = ref<IMeasuredNetwork[]>();
const host_ = ref<{ id: string; name: string }>(); // the machine WTF runs on
const guess = computed(() => {
  if (!currentDevice.value || !measuredNetworks_.value || !host_.value) {
    return undefined;
  }
  const device = currentDevice.value;
  const g = guessConnection(
    device,
    host_.value.id,
    measuredNetworks_.value.map((n) => ({
      ...n,
      justStarted: measuringFor(store.getNetwork(n.id), kJustStartedMS),
    })),
    [device, ...store.getDevices.filter((d) => d.id !== device.id)]
  );
  const label = kConnections_.find((c) => c.value === g.connection)?.label;
  const why = label
    ? `WTF guesses ${label}${g.certainty ? `, ${g.certainty}` : ''}: ${g.why}`
    : `WTF cannot tell: ${g.why}`;
  return { label, why: why.replaceAll('{host}', host_.value.name) };
});
const fetchingForGuess_ = ref(false);
async function fetchForGuess_(device: IDevice) {
  fetchingForGuess_.value = true;
  try {
    const [host, networks] = await Promise.all([
      fetchHost(),
      Promise.all(
        Object.keys(device.attachedNetworks ?? {}).map(async (id) => {
          const health = await proxyAPI.fetchNetworkHealth(id);
          const recent =
            health.status === 'None'
              ? []
              : await proxyAPI.fetchRecentMeasurements({ network: id });
          return { id, health, recent };
        })
      ),
    ]);
    if (currentDevice.value?.id === device.id) {
      host_.value = host;
      measuredNetworks_.value = networks;
    }
  } catch {
    // the API has logged it: no guess is shown
  } finally {
    if (currentDevice.value?.id === device.id) {
      fetchingForGuess_.value = false;
    }
  }
}
const showsGuess_ = computed(
  () =>
    props.part !== 'history' && (props.allowEdit || connection.value === null)
);
watch(
  () => (showsGuess_.value ? currentDevice.value?.id : undefined),
  (id) => {
    measuredNetworks_.value = undefined;
    if (id && currentDevice.value) {
      void fetchForGuess_(currentDevice.value);
    }
  },
  { immediate: true }
);

// the device's history (shown with the extra details): the snapshots rolled into it
const history = ref<IDeviceHistoryRow[] | undefined>();

async function fetchHistory_(id: string) {
  try {
    const rows = await proxyAPI.fetchDeviceHistory(id);
    if (id === currentDevice.value?.id) {
      history.value = rows;
      store.fetchNetworks([
        ...new Set(rows.flatMap((r) => Object.keys(r.attachedNetworks))),
      ]);
    }
  } catch {
    // fetchDeviceHistory has logged it
  }
}

watch(
  () => (showsHistory_.value ? currentDevice.value?.id : undefined),
  (id) => {
    history.value = undefined;
    if (id) {
      fetchHistory_(id);
    }
  },
  { immediate: true }
);

function unique_(a: string[]): string[] {
  return [...new Set(a)];
}

const historyColumns_: IHistoryColumn<IDeviceHistoryRow>[] = [
  { label: 'Name', cell: (r) => (r.name ? [{ text: r.name }] : []) },
  {
    label: 'Hardware Addresses',
    cell: (r) =>
      unique_(
        Object.values(r.attachedNetworks).flatMap((a) => a.hardwareAddresses)
      ).map((t) => ({ text: t })),
  },
  {
    label: 'Addresses',
    cell: (r) =>
      unique_(
        Object.values(r.attachedNetworks).flatMap((a) => a.localAddresses)
      ).map((t) => ({ text: t })),
  },
  {
    label: 'Networks',
    cell: (r) =>
      Object.keys(r.attachedNetworks).map((id) => {
        const n = store.getNetwork(id);
        return { text: n ? GetNetworkName(n) : id, link: GetNetworkLink(id) };
      }),
  },
];

interface IExtendedDevice extends IDevice {
  localAddresses: string;
  attachedNetworks: any;
  attachedFullNetworkObjects: INetwork[];
}

let currentDeviceDetails = computed<IExtendedDevice | undefined>(() => {
  if (currentDevice.value) {
    let attachedFullNetworkObjects = [] as INetwork[];
    let attachedNetworkInfo = {} as { [key: string]: object };
    Object.keys(currentDevice.value.attachedNetworks).forEach(
      (element: any) => {
        const thisNWI = currentDevice.value.attachedNetworks[
          element
        ] as INetworkAttachmentInfo;
        let netName = '?';
        const thisNetObj: INetwork = store.getNetwork(element);
        if (thisNetObj) {
          netName = GetNetworkName(thisNetObj);
          attachedFullNetworkObjects.push(thisNetObj);
        }
        attachedNetworkInfo[element] = { ...thisNWI, name: netName };
      }
    );
    attachedFullNetworkObjects = SortNetworks(attachedFullNetworkObjects);
    return {
      ...currentDevice.value,
      ...{
        localAddresses: localNetworkAddresses().join(', '),
        attachedNetworks: attachedNetworkInfo,
        attachedFullNetworkObjects: attachedFullNetworkObjects,
      },
    };
  }
  return undefined;
});

// for a host-internal device, the networks it is on, by name; needs their interfaces' details
watch(
  () => currentDeviceDetails.value?.attachedFullNetworkObjects ?? [],
  (networks) => store.fetchMissingInterfacesOf(networks),
  { immediate: true }
);
const hostInternalOn_ = computed<string | undefined>(() =>
  currentDevice.value &&
  IsHostInternalDevice(currentDevice.value, store.isHostInternalNetwork)
    ? currentDeviceDetails.value?.attachedFullNetworkObjects
        .map(GetNetworkName)
        .join(', ')
    : undefined
);

const aliases = computed<string[] | undefined>(() => {
  // priority 0 names are all terrible - basically IP addresses
  return currentDevice.value?.names
    ?.filter((m) => m.priority > 1)
    .map((m) => m.name)
    .slice(1);
});
</script>

<template>
  <div v-if="currentDevice && props.part !== 'history'" class="q-pa-sm">
    <div class="row">
      <div class="col-3">Name</div>
      <div class="col">
        <span>{{ currentDevice.name }}</span>
        <q-icon dense dark size="xs" name="edit" v-if="props.allowEdit" />
        <PopupEditTextField v-if="props.allowEdit" ref="editNamePopup" :defaultValue="defaultDisplayedNameForPopup_"
          :initialValue="currentDevice?.userOverrides?.name" @update:userSetValue="notifyOfDeviceNameEdit_"
          :validator="validateDeviceName_" validateFailedMsg="More than 1 chars required"
          thingBeingEdited="Device Name" />
      </div>
      <div class="col-auto">
        <q-btn
          outline
          no-caps
          dense
          size="sm"
          padding="2px 8px"
          color="primary"
          :loading="isInspecting"
          @click="inspectDevice"
        >
          Inspect
          <template v-slot:loading>
            <q-spinner size="1em" class="q-mr-xs" /> Inspecting...
          </template>
          <q-tooltip
            >Ping it and scan its ports now, to know better what it is and how
            it is connected</q-tooltip
          >
        </q-btn>
      </div>
    </div>
    <div class="row" v-if="aliases && aliases.length >= 1">
      <div class="col-3">{{ PluralizeNoun('Alias', aliases.length) }}</div>
      <div class="col">{{ aliases.join(', ') }}</div>
    </div>
    <div class="row">
      <div class="col-3">ID</div>
      <div class="col">
        <ReadOnlyTextWithHover :message="currentDevice.id" :link="props.includeLinkToDetailsPage
          ? `/#/device/${currentDevice.id}`
          : undefined
          " />
        <Link2DetailsPage :link="'/#/device/' + currentDevice.id" v-if="props.includeLinkToDetailsPage" />
      </div>
    </div>
    <div class="row" v-if="props.allowEdit || currentDevice?.userOverrides?.notes">
      <div class="col-3">Notes</div>
      <div class="col">
        <span>{{ currentDevice?.userOverrides?.notes }}</span>
        <q-icon dense dark size="xs" name="edit" v-if="props.allowEdit" />
        <PopupEditTextField ref="editNotesPopup" v-if="props.allowEdit" defaultValue=""
          :initialValue="currentDevice?.userOverrides?.notes" @update:userSetValue="notifyOfDeviceNotesEdit_"
          thingBeingEdited="Notes" />
      </div>
    </div>
    <div class="row" v-if="props.allowEdit || currentDevice?.userOverrides?.tags">
      <div class="col-3">Tags</div>
      <div class="col">
        <span v-for="d in currentDevice?.userOverrides?.tags" v-bind:key="d">
          <q-chip color="info" text-color="white"> {{ d }} </q-chip>
        </span>
        <q-icon dense dark size="xs" name="edit" v-if="props.allowEdit" />
        <PopupEditTagsListField ref="editTagsPopup" v-if="props.allowEdit" :defaultValue="[]"
          :initialValue="currentDevice?.userOverrides?.tags" @update:userSetValue="notifyOfDeviceTagsEdit_"
          thingBeingEdited="Tags" />
      </div>
    </div>
    <div class="row items-center" v-if="props.allowEdit || currentDevice?.userOverrides?.watch">
      <div class="col-3">Watch</div>
      <div class="col">
        <q-toggle v-if="props.allowEdit" dense :model-value="watched" @update:model-value="notifyOfDeviceWatchEdit_" />
        <span class="text-grey-8" :class="{ 'q-ml-sm': props.allowEdit }">{{
          watched
            ? 'Probed with every measurement burst: its round-trip time and loss are among its measurements'
            : 'Probe it with every measurement burst, as a gateway is, to chart its round-trip time and loss'
        }}</span>
      </div>
    </div>
    <!-- one inside a computer (a docker container) is on neither a wire nor Wi-Fi -->
    <div
      class="row"
      :class="{ 'items-center': props.allowEdit }"
      v-if="props.allowEdit || connection || !hostInternalOn_"
    >
      <div class="col-3">Connection</div>
      <div class="col">
        <q-btn-toggle
          v-if="props.allowEdit"
          dense
          no-caps
          unelevated
          size="sm"
          padding="2px 6px"
          color="grey-3"
          text-color="black"
          toggle-color="primary"
          :options="kConnections_"
          :model-value="connection"
          @update:model-value="notifyOfDeviceConnectionEdit_"
        />
        <span v-else-if="connection"
          >{{ kConnections_.find((c) => c.value === connection)?.label }}
          <q-icon name="mdi-information-outline" class="text-grey-7 q-ml-xs" />
          <q-tooltip>You set this, on the device's own page</q-tooltip></span
        >
        <span v-if="showsGuess_ && guess" :class="{ 'q-ml-sm': props.allowEdit }"
          ><!-- beside the choices, it could be taken for the one made
          --><template v-if="props.allowEdit">{{
            guess.label ? `WTF guesses ${guess.label}` : 'WTF cannot tell'
          }}</template
          ><template v-else>{{ guess.label ?? 'Not known' }}</template>
          <q-icon name="mdi-information-outline" class="text-grey-7 q-ml-xs" />
          <q-tooltip max-width="30em">{{ guess.why }}</q-tooltip></span
        >
        <span
          v-else-if="showsGuess_ && fetchingForGuess_"
          class="text-grey-8"
          :class="{ 'q-ml-sm': props.allowEdit }"
          >loading...</span
        >
      </div>
    </div>
    <div class="row" v-if="currentDevice.type">
      <div class="col-3">
        {{ PluralizeNoun('Type', currentDevice.type.length) }}
      </div>
      <div class="col">{{ currentDevice.type.map(DeviceTypeLabel).join(', ') }}</div>
    </div>
    <div class="row" v-if="IsProbablyPhoneOrTablet(currentDevice) && !hostInternalOn_">
      <div class="col-3">Type</div>
      <div class="col text-grey-8">{{ kProbablyPhoneOrTablet }}</div>
    </div>
    <div class="row" v-if="hostInternalOn_">
      <div class="col-3">Host-Internal</div>
      <div class="col">Yes: only on {{ hostInternalOn_ }}, inside one computer</div>
    </div>
    <div class="row" v-if="currentDevice.icon">
      <div class="col-3">Icon</div>
      <div class="col">
        <img :src="currentDevice.icon.toString()" width="24" height="24" />
      </div>
    </div>
    <div class="row" v-if="currentDevice.manufacturer">
      <div class="col-3">Manufacturer</div>
      <div class="col">
        <span v-if="
          currentDevice.manufacturer.shortName ||
          currentDevice.manufacturer.fullName
        ">{{
          currentDevice.manufacturer.shortName ||
          currentDevice.manufacturer.fullName
        }}</span>
        <span v-if="currentDevice.manufacturer.webSiteURL">
          <span v-if="
            currentDevice.manufacturer.shortName ||
            currentDevice.manufacturer.fullName
          ">;
          </span>
          Link:
          <a :href="currentDevice.manufacturer.webSiteURL" target="_blank">{{
            currentDevice.manufacturer.webSiteURL
          }}</a>
        </span>
      </div>
    </div>
    <div class="row" v-if="currentDevice.operatingSystem">
      <div class="col-3">OS</div>
      <div class="col">
        {{
          currentDevice.operatingSystem.fullVersionedName ??
          currentDevice.operatingSystem.majorOSCategory
        }}
      </div>
    </div>
    <div class="row" v-if="currentDevice.seen">
      <div class="col-3">Seen</div>

      <div class="col">
        <div class="row" v-for="[seenType, seenRange] in Object.entries(currentDevice.seen)" v-bind:key="seenType">
          <div v-if="props.showSeenDetails || seenType == 'Ever'" class="col"
            style="min-width: min(18em, 100%); max-width: 24em">
            <ReadOnlyTextWithHover :message="FormatIDateTimeRange(seenRange) ?? ''" class="nowrap" />
          </div>
          <div v-if="props.showSeenDetails" class="col no-wrap truncateWithElipsis">
            <span v-if="seenType != 'Ever'">via</span> {{ seenType }}
          </div>
        </div>
      </div>
    </div>
    <div class="row" v-if="currentDevice.attachedNetworks && currentDeviceDetails">
      <div class="col-3">
        {{
          PluralizeNoun(
            'Network',
            currentDeviceDetails.attachedFullNetworkObjects.length
          )
        }}
      </div>
      <div class="col">
        <div class="row" v-for="attachedNet in currentDeviceDetails.attachedFullNetworkObjects"
          v-bind:key="attachedNet.id">
          <div class="col" v-if="
            props.showOldNetworks ||
            (attachedNet.seen?.upperBound &&
              DateTime.fromJSDate(attachedNet.seen?.upperBound).diffNow(
                'minutes'
              ).minutes > -10)
          ">
            <div class="row">
              <div class="col no-wrap truncateWithElipsis">
                <ReadOnlyTextWithHover :message="GetNetworkName(attachedNet)" :popupTitle="GetNetworkName(attachedNet) + ' (' + attachedNet.id + ')'
                  " :link="GetNetworkLink(attachedNet.id)" />
              </div>
            </div>
            <div class="row" v-if="
              currentDevice.attachedNetworks[attachedNet.id].hardwareAddresses
            ">
              <div class="col-1" />
              <div class="col no-wrap truncateWithElipsis">
                {{
                  PluralizeNoun(
                    'Hardware Address',
                    currentDevice.attachedNetworks[attachedNet.id]
                      .hardwareAddresses.length
                  )
                }}
              </div>
              <div class="col no-wrap truncateWithElipsis">
                <ReadOnlyTextWithHover :message="currentDevice.attachedNetworks[
                  attachedNet.id
                ].hardwareAddresses.join(', ')
                  " />
              </div>
            </div>
            <div class="row" v-if="
              currentDevice.attachedNetworks[attachedNet.id].localAddresses
            ">
              <div class="col-1" />
              <div class="col no-wrap truncateWithElipsis">
                {{
                  PluralizeNoun(
                    'Network Address Binding',
                    currentDevice.attachedNetworks[attachedNet.id]
                      .localAddresses.length
                  )
                }}
              </div>
              <div class="col no-wrap truncateWithElipsis">
                <ReadOnlyTextWithHover :message="currentDevice.attachedNetworks[
                  attachedNet.id
                ].localAddresses.join(', ')
                  " />
              </div>
            </div>
            <div class="row" v-if="attachedNet.seen">
              <div class="col-1" />
              <div class="col no-wrap truncateWithElipsis">Seen</div>
              <div class="col no-wrap truncateWithElipsis">
                <ReadOnlyTextWithHover :message="FormatIDateTimeRange(attachedNet.seen)" />
              </div>
            </div>
          </div>
        </div>
      </div>
    </div>
    <div class="row">
      <div class="col-3">
        {{ PluralizeNoun('Service', GetServices(currentDevice).length) }}
      </div>
      <div class="col">
        <div class="row" v-for="svc in GetServices(currentDevice)" v-bind:key="svc.name">
          <div class="col-1 serviceIcon">
            <img v-if="ComputeServiceTypeIconURL(svc.name).url" :src="ComputeServiceTypeIconURL(svc.name).url"
              height="20" width="20" />
          </div>
          <div class="col-1 serviceName">{{ svc.name }}</div>
          <div class="col">
            <div class="row wrap">
              <a v-for="l in svc.links" v-bind:href="l.href" v-bind:key="l.href" class="list-items" target="_blank">{{
                l.href }}</a>
            </div>
          </div>
        </div>
      </div>
    </div>
    <div class="row">
      <div class="col-3">Open Ports</div>
      <div class="col">
        <span v-if="currentDevice.openPorts">{{
          currentDevice.openPorts.join(', ')
        }}</span>
      </div>
    </div>
    <div class="row" v-if="showsHistory_ && history && history.length">
      <div class="col-3">History</div>
      <div class="col">
        <HistoryTable :rows="history" :columns="historyColumns_" />
      </div>
    </div>
    <div class="row" v-if="currentDevice.attachedNetworkInterfaces && props.showExtraDetails">
      <div class="col-3">
        {{
          PluralizeNoun(
            'Attached Network Interface',
            currentDevice.attachedNetworkInterfaces.length
          )
        }}
      </div>
      <div class="col">
        <NetworkInterfacesDetails :network-interface-ids="currentDevice.attachedNetworkInterfaces"
          :showInactiveInterfaces="props.showInactiveInterfaces" />
      </div>
    </div>
    <div class="row" v-if="currentDevice.userOverrides && props.showExtraDetails">
      <div class="col-3">USEROVERRIDES</div>
      <div class="col">
        <json-viewer :value="currentDevice.userOverrides" :expand-depth="0" copyable sort
          class="debugInfoJSONViewers" />
      </div>
    </div>
    <div class="row" v-if="currentDevice.debugProps && props.showExtraDetails">
      <div class="col-3">DEBUG INFO</div>
      <div class="col">
        <json-viewer :value="currentDevice.debugProps" :expand-depth="0" copyable sort class="debugInfoJSONViewers" />
      </div>
    </div>
  </div>
  <div v-else-if="currentDevice && props.part === 'history'" class="q-pa-sm">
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
.list-items {
  padding-right: 1em;
  max-width: 100%;
  overflow-wrap: anywhere; // a link has no spaces to wrap at
}

// where the panel is narrow (a phone), a label still never runs into what it is the label of
.col-3 {
  min-width: 6.1em;
}

.serviceIcon {
  min-width: 24px;
}

.serviceName {
  min-width: 3em;
}
</style>
