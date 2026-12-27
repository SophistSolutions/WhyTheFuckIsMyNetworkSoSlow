<script setup lang="ts">
import { onMounted, onUnmounted, ref, computed, ComputedRef, watch } from 'vue';
import { useRoute, useRouter } from 'vue-router';
import { QTableColumn, useQuasar } from 'quasar';
import { DateTime, Duration } from "luxon";

import { IDevice } from 'src/models/device/IDevice';
import {
  ComputeDeviceTypeIconURLs,
  ComputeOSIconURLList,
  ComputeServiceTypeIconURLs,
  IsProbablyPhoneOrTablet,
  kProbablyPhoneOrTablet,
} from 'src/models/device/Utils';
import { INetwork } from 'src/models/network/INetwork';
import {
  FormatAttachedNetworkLocalAddresses,
  GetNetworkLink,
  GetNetworkName,
  GetServices,
  SortNetworks,
  GetAttachedNetworksAsNetworks,
  IsHostInternalDevice,
  kHostInternalDevice,
} from 'src/models/network/Utils';
import { useFittingColumns } from 'src/utils/FittingColumns';
import { useViewOptions } from 'src/utils/ViewOptions';

// Components
import Search from 'src/components/Search.vue';
import PageOptions from 'src/components/PageOptions.vue';
import DeviceDetails from 'src/components/DeviceDetails.vue';
import ReadOnlyTextWithHover from 'src/components/ReadOnlyTextWithHover.vue';
import Link2DetailsPage from 'src/components/Link2DetailsPage.vue';

import { useNetStateStore } from 'src/stores/Net-State-store';
const $q = useQuasar();

const store = useNetStateStore();

const props = defineProps({
  selectedNetworkink: { type: String, required: false, default: null },
});

let polling: null | NodeJS.Timeout = null;

const loading = computed<boolean>(
  // could use numberOfOutstandingLoadRequests or numberOfTimesLoaded depending if we want to show when 'reloading'
  () => store.getLoading_Devices.numberOfOutstandingLoadRequests > 0
);

const selectableServices = ref([
  {
    label: 'Other',
    value: 'other',
  },
  {
    label: 'Print',
    value: 'print',
  },
  {
    label: 'RDP (Remote Desktop)',
    value: 'rdp',
  },
  {
    label: 'SSH',
    value: 'ssh',
  },
  {
    label: 'SMB (Windows Network FS)',
    value: 'smb',
  },
  {
    label: 'Web (HTTP/HTTPS)',
    value: 'web',
  },
]);

// How this page was last viewed - its columns, sort and filters (as last set, by you or by a link to this page) - kept
// in this browser
const pageUserOptions = useViewOptions('Devices-Page-User-Options', {
  VisibleColumns: [
    'name',
    'type',
    'operatingSystem',
    'manufacturerSummary',
    'lastSeenAt',
    'services',
    'localAddresses',
    'networksSummary',
    'expand',
  ],
  SortBy: null as string | null,
  SortDescending: false,
  OnNetwork: null as string | null,
  Seen: null as string | null, // an ISO duration: seen within it, or (if negative) not seen within it
  WatchedOnly: false, // only the devices watched (probed with every measurement burst)
  HostInternal: 'Hidden' as 'Hidden' | 'Shown' | 'Only', // devices only on a network inside one computer: docker containers, VMs
  WithServices: selectableServices.value.map((x) => x.value),
  Search: '',
  OptionsPinned: false, // its options stay open (PageOptions)
});

const filterIsSetToAllowAllServices = computed<boolean>(() => {
  return (
    pageUserOptions.value.WithServices.length ===
    selectableServices.value.length
  );
});

const filterIsSetToAllowEmptyServices = computed<boolean>(() => {
  return pageUserOptions.value.WithServices.length === 0;
});

const selectServicesFilter_icon = computed<string>(() => {
  if (filterIsSetToAllowAllServices.value) {
    return 'mdi-close-box';
  }
  if (
    pageUserOptions.value.WithServices.length > 0 &&
    !filterIsSetToAllowAllServices.value
  ) {
    return 'mdi-minus-box';
  }
  return 'mdi-checkbox-blank-outline';
});

function selectServicesFilter_ToggleSelectAll() {
  if (filterIsSetToAllowAllServices.value) {
    pageUserOptions.value.WithServices = [];
  } else {
    pageUserOptions.value.WithServices = selectableServices.value.map(
      (x) => x.value
    );
  }
}

const selectableNetworks = computed<object[]>(() => {
  const r: object[] = [
    {
      label: 'Any',
      value: null,
    },
  ];
  SortNetworks(allAvailableNetworks.value).forEach((n) => {
    r.push({
      label: GetNetworkName(n),
      value: n.id,
    });
  });
  return r;
});

const selectableTimeframes = ref<object[]>([
  {
    label: 'Ever',
    value: null,
  },
  {
    label: 'Last Few Minutes',
    value: 'PT3.9M',
  },
  {
    label: 'Last Hour',
    value: 'PT1H',
  },
  {
    label: 'Last Day',
    value: 'P1D',
  },
  {
    label: '>15 Min Ago',
    value: '-PT15M',
  },
  {
    label: '>1 Day Ago',
    value: '-P1D',
  },
]);

function rowClicked(props: { expand: boolean }) {
  props.expand = !props.expand;
}

let allAvailableNetworks: ComputedRef<INetwork[]> = computed(
  () => store.getAvailableNetworks
);

function mkTblHdr_(o: {
  name: string;
  classes?: string;
  align?: 'left' | 'center' | 'right';
  sortable?: boolean;
  headerClasses?: string;
  label: string;
  headerStyle?: string;
  sort?: any;
  field?: any;
}): QTableColumn {
  return {
    ...o,
    field: o.field ?? o.name,
    classes: o.classes ?? 'truncateWithElipsis',
    align: o.align ?? 'left',
    sortable: o.sortable === undefined ? true : o.sortable,
    headerClasses: o.headerClasses ?? 'truncateWithElipsis cellNoScribble',
  };
}
const tableHeaders = ref([
  mkTblHdr_({
    name: 'name',
    label: 'Name',
    headerStyle: 'width: 20%; ',
  }),
  mkTblHdr_({
    name: 'type',
    label: 'Type',
    headerStyle: 'width: 5em',
  }),
  mkTblHdr_({
    name: 'operatingSystem',
    label: 'OS',
    headerStyle: 'width: 5em',
  }),
  mkTblHdr_({
    name: 'manufacturerSummary',
    label: 'Manufacturer',
    classes: 'truncateWithElipsis cellNoScribble',
    headerStyle: 'width: 18%; ',
  }),
  mkTblHdr_({
    name: 'lastSeenAt',
    label: 'Last Seen',
    classes: 'truncateWithElipsis cellNoScribble',
    headerStyle: 'width: 9em; ',
    field: (row) => row.seen?.Ever?.upperBound,
  }),
  mkTblHdr_({
    name: 'services',
    label: 'Services',
    align: 'center',
    headerStyle: 'width: 7em',
  }),
  mkTblHdr_({
    name: 'localAddresses',
    label: 'Local Address',
    headerStyle: 'width: 12%; ',
  }),
  mkTblHdr_({
    name: 'networksSummary',
    field: 'attachedNetworks',
    label: 'Networks',
    headerStyle: 'width: 12%; ',
  }),
  mkTblHdr_({
    name: 'expand',
    label: 'Details',
    align: 'center',
    headerStyle: 'width: 6.7em; ',
  }),
]);

const { listWidth, fittingColumns, withRoomNoted, withWidths } = useFittingColumns(
  () => pageUserOptions.value.VisibleColumns,
  [
    { name: 'name', minWidth: 110 },
    { name: 'expand', minWidth: 87 },
    { name: 'type', minWidth: 65 },
    { name: 'lastSeenAt', minWidth: 117 },
    { name: 'localAddresses', minWidth: 80 },
    { name: 'operatingSystem', minWidth: 60 },
    { name: 'manufacturerSummary', minWidth: 85 },
    { name: 'services', minWidth: 91 },
    { name: 'networksSummary', minWidth: 65 },
  ]
);

const route = useRoute();
const router = useRouter();

let allDevices: ComputedRef<IDevice[]> = computed(() => store.getDevices);

// Which networks are host-internal takes their interfaces' details: fetch the ones not here yet
watch(allAvailableNetworks, (n) => store.fetchMissingInterfacesOf(n), {
  immediate: true,
});

const hostInternalDeviceIDs = computed<Set<string>>(
  () =>
    new Set(
      allDevices.value
        .filter((d) => IsHostInternalDevice(d, store.isHostInternalNetwork))
        .map((d) => d.id)
    )
);

// The host-internal devices left out, unless asked for. Not one the user watches; and none while one network is picked -
// a link to docker's network, say, lists its devices.
const hiddenHostInternalDeviceIDs = computed<Set<string>>(() =>
  pageUserOptions.value.HostInternal !== 'Hidden' ||
  pageUserOptions.value.OnNetwork != null
    ? new Set()
    : new Set(
        allDevices.value
          .filter(
            (d) =>
              hostInternalDeviceIDs.value.has(d.id) && !d.userOverrides?.watch
          )
          .map((d) => d.id)
      )
);

const selectableHostInternal = computed<object[]>(() => [
  {
    label:
      hiddenHostInternalDeviceIDs.value.size > 0
        ? `Hidden (${hiddenHostInternalDeviceIDs.value.size})`
        : 'Hidden',
    value: 'Hidden',
  },
  { label: 'Shown', value: 'Shown' },
  { label: 'Only these', value: 'Only' },
]);

let filtered: ComputedRef<boolean> = computed(
  () =>
    pageUserOptions.value.OnNetwork != null ||
    pageUserOptions.value.Seen !== null ||
    pageUserOptions.value.WatchedOnly ||
    pageUserOptions.value.HostInternal === 'Only' ||
    hiddenHostInternalDeviceIDs.value.size > 0 || // so as the page starts, too - where there are any to hide
    pageUserOptions.value.Search != '' ||
    !filterIsSetToAllowAllServices.value
);

function clearFilter() {
  pageUserOptions.value.OnNetwork = null;
  pageUserOptions.value.Seen = null;
  pageUserOptions.value.WatchedOnly = false;
  pageUserOptions.value.HostInternal = 'Shown';
  pageUserOptions.value.WithServices = selectableServices.value.map(
    (x) => x.value
  );
  pageUserOptions.value.Search = '';
}

// A network remembered from an earlier database, or since gone, would list no devices, under its bare ID
watch(
  () => store.getLoading_Networks.numberOfTimesLoaded,
  () => {
    const n = pageUserOptions.value.OnNetwork;
    if (n != null && !store.rolledUpAvailableNetworkIDs.has(n)) {
      pageUserOptions.value.OnNetwork = null;
    }
  }
);

let filteredExtendedDevices: ComputedRef<object[]> = computed(() => {
  const result: object[] = [];
  const onNetwork = pageUserOptions.value.OnNetwork;
  const seen = pageUserOptions.value.Seen;
  const search = pageUserOptions.value.Search;
  allDevices.value.forEach((i: IDevice) => {
    let passedFilter = i != null;
    if (
      passedFilter &&
      !(
        onNetwork == null ||
        Object.prototype.hasOwnProperty.call(i.attachedNetworks, onNetwork)
      )
    ) {
      passedFilter = false;
    }
    if (
      passedFilter &&
      (pageUserOptions.value.HostInternal === 'Only'
        ? !hostInternalDeviceIDs.value.has(i.id)
        : hiddenHostInternalDeviceIDs.value.has(i.id))
    ) {
      passedFilter = false;
    }
    if (passedFilter && pageUserOptions.value.WatchedOnly && !i.userOverrides?.watch) {
      passedFilter = false;
    }
    if (passedFilter && seen !== null) {
      if (i.seen?.Ever?.upperBound == null) {
        // not sure how to treat missing data so for now treat as passed filter
      } else {
        const timeSinceSeenAsMS =
          Date.now() - new Date(i.seen?.Ever?.upperBound).getTime();
        const selectedTimeframeAsMS = Duration.fromISO(seen).as('milliseconds');
        // selectedTimeframeAsMS can be > 0 or < 0
        if (selectedTimeframeAsMS > 0) {
          if (timeSinceSeenAsMS > selectedTimeframeAsMS) {
            passedFilter = false;
          }
        } else {
          if (timeSinceSeenAsMS < -selectedTimeframeAsMS) {
            passedFilter = false;
          }
        }
      }
    }
    if (passedFilter && !filterIsSetToAllowAllServices.value) {
      var itsServices = GetServices(i);
      if (filterIsSetToAllowEmptyServices.value) {
        passedFilter = itsServices.length == 0;
      } else {
        passedFilter =
          itsServices
            .map((x) => x.name)
            .filter((value) =>
              pageUserOptions.value.WithServices.includes(value)
            ).length > 0;
      }
    }
    if (passedFilter) {
      const r = {
        ...i,
        ...{
          localAddresses: FormatAttachedNetworkLocalAddresses(
            i.attachedNetworks
          ),
          manufacturerSummary:
            i.manufacturer == null
              ? ''
              : i.manufacturer.fullName || i.manufacturer.shortName,
          services: GetServices(i),
        },
      };
      if (
        search === '' ||
        JSON.stringify(r).toLowerCase().includes(search.toLowerCase())
      ) {
        result.push(r);
      }
    }
  });
  // standardize results to same order each time, and let list control do real user sorting
  // NO- DEFAULT TO ORDER RETURNED BY WEBSERVICE, SINCE THAT MAYBE THE MOST NATURAL ORDER
  // result.sort((a: any, b: any) => {
  //   if (a.id < b.id) {
  //     return -1;
  //   }
  //   if (a.id > b.id) {
  //     return 1;
  //   }
  //   return 0;
  // });
  return result;
});

const kRefreshFrequencyInSeconds_: number = 15;

onMounted(() => {
  // @see https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/14
  // This works, but maybe cleaner to do within the router, but wasn't able to get
  // working (so far)
  if (route.query.selectedNetwork) {
    const s: string = route.query.selectedNetwork as string;
    router.replace({
      path: route.path,
      // params: { selectedNetwork: this.$route.query.selectedNetwork },
    });
    // a link here (a network's count of devices) lists that network's devices - so not filtered by anything else. Hidden
    // hides none of them, so it stays, for when the user goes back to every network
    const keepHidden = pageUserOptions.value.HostInternal !== 'Shown';
    clearFilter();
    pageUserOptions.value.HostInternal = keepHidden ? 'Hidden' : 'Shown';
    pageUserOptions.value.OnNetwork = s;
  }

  // first time check quickly, then more gradually
  store.fetchActiveDevices();
  store.fetchAvailableNetworks();
  if (polling) {
    clearInterval(polling);
  }
  polling = setInterval(() => {
    store.fetchActiveDevices();
    store.fetchAvailableNetworks();
  }, kRefreshFrequencyInSeconds_ * 1000);
});

onUnmounted(() => {
  if (polling) {
    clearInterval(polling);
  }
});

// no pages (rowsPerPage 0 shows every row); the sort is remembered
const pagination = computed({
  get: () => ({
    page: 1,
    rowsPerPage: 0,
    sortBy: pageUserOptions.value.SortBy,
    descending: pageUserOptions.value.SortDescending,
  }),
  set: (p: { sortBy?: string | null; descending?: boolean }) => {
    pageUserOptions.value.SortBy = p.sortBy ?? null;
    pageUserOptions.value.SortDescending = p.descending ?? false;
  },
});
</script>

<template>
  <PageOptions v-model:pinned="pageUserOptions.OptionsPinned" :filtered="filtered"
    :nItemsSelected="filteredExtendedDevices.length" :nTotalItems="allDevices.length" itemsName="devices"
    @clearFilter="clearFilter">
    <template #filters>
      <q-select dense hide-details="true" :options="selectableNetworks" v-model="pageUserOptions.OnNetwork" emit-value
        map-options label="On network" style="min-width: 150px" dark :options-dark="false" />
      <q-select dense hide-details="true" :options="selectableTimeframes" v-model="pageUserOptions.Seen" label="Seen"
        emit-value map-options style="min-width: 150px" dark :options-dark="false" />
      <q-select dense hide-details="true" :options="selectableHostInternal" v-model="pageUserOptions.HostInternal"
        label="Host-internal" emit-value map-options style="min-width: 120px" dark :options-dark="false">
        <q-tooltip>Devices only on a network inside one computer: docker containers, virtual machines.<br />Hidden: left
          out, but for those you watch - and a network you pick still lists all its devices.</q-tooltip>
      </q-select>
      <q-checkbox dense dark v-model="pageUserOptions.WatchedOnly" label="Watched">
        <q-tooltip>Only the devices watched: probed with every measurement burst</q-tooltip>
      </q-checkbox>
      <q-select dense small multiple hide-details="true" hint="Any=>no filter; multiple=>OR" hide-hint
        :options="selectableServices" emit-value map-options v-model="pageUserOptions.WithServices"
        label="With services" style="min-width: 150px" dark :options-dark="false">
        <template v-slot:before-options>
          <q-item>
            <q-item-section @click="selectServicesFilter_ToggleSelectAll">
              <div class="row no-wrap items-baseline">
                <q-icon :color="pageUserOptions.WithServices.length > 0 ? 'indigo darken-4' : ''"
                  :name="selectServicesFilter_icon" left />
                {{
                  filterIsSetToAllowAllServices ? 'Select None' : 'Select All'
                }}
              </div>
            </q-item-section>
          </q-item>
          <q-separator />
        </template>
        <template v-slot:selected>
          <div v-if="filterIsSetToAllowAllServices">
            Any
          </div>
          <q-chip dark dense v-if="1 == pageUserOptions.WithServices.length">
            {{
              selectableServices.find((a) => a.value == pageUserOptions.WithServices[0])
                ?.label
            }}
          </q-chip>
          <q-chip dark dense v-if="1 < pageUserOptions.WithServices.length && !filterIsSetToAllowAllServices">
            {{
              selectableServices.find((a) => a.value == pageUserOptions.WithServices[0])
                ?.label
            }}
          </q-chip>
          <q-chip dark dense v-if="1 < pageUserOptions.WithServices.length && !filterIsSetToAllowAllServices">
            + {{ pageUserOptions.WithServices.length - 1 }} other(s)
          </q-chip>
          <div v-if="filterIsSetToAllowEmptyServices">None</div>
        </template>
      </q-select>
      <Search v-model:searchFor="pageUserOptions.Search" />
    </template>
    <template #shown>
      <q-select v-model="pageUserOptions.VisibleColumns" multiple dense options-dense
        :display-value="$q.lang.table.columns" emit-value map-options :options="withRoomNoted(tableHeaders)" option-value="name"
        style="min-width: 150px" label="Shown" dark :options-dark="false" />
    </template>
  </PageOptions>
  <q-page padding class="justify-center row">
    <q-card class="pageCard listCard col-12 col-sm-11">
      <q-card-section style="border: none">
        <div class="row text-h5">Devices</div>
        <q-resize-observer @resize="(size) => (listWidth = size.width)" />
        <!-- virtual-scroll: render only the rows on screen - otherwise every change to any device re-renders every row,
          and there may be thousands; its target is the page, so the table still scrolls with the page, unpaginated -->
        <q-table dense table-class="itemList " :rows="filteredExtendedDevices" :columns="withWidths(tableHeaders)" separator="none"
          row-key="id" :visible-columns="fittingColumns" v-model:pagination="pagination" hide-bottom flat
          :loading="loading" virtual-scroll virtual-scroll-target="body">
          <template v-slot:body="props">
            <q-tr :props="props">
              <q-td :props="props" key="name">
                <!-- a long name is cut short, never the marks after it -->
                <div class="row no-wrap items-center">
                  <ReadOnlyTextWithHover class="truncateWithElipsis" style="min-width: 0" :message="props.row.name"
                    :link="'/#/device/' + props.row.id" />
                  <q-icon v-if="props.row.userOverrides?.watch" name="mdi-eye-outline" size="xs" class="q-ml-xs"
                    style="flex: none"><q-tooltip>Watched: probed with every measurement burst</q-tooltip></q-icon>
                  <q-icon v-if="hostInternalDeviceIDs.has(props.row.id)" name="mdi-cube-outline" size="xs"
                    class="q-ml-xs hostInternalMark" style="flex: none"><q-tooltip>{{ kHostInternalDevice }}</q-tooltip></q-icon>
                </div>
              </q-td>
              <q-td :props="props" key="type">
                <span v-for="(t, i) in ComputeDeviceTypeIconURLs(props.row.type)" :key="i">
                  <img v-if="t.url" :src="t.url" height="20" width="20" />
                  <q-tooltip v-if="t.url">{{ t.label }}</q-tooltip>
                  <ReadOnlyTextWithHover v-if="!t.url" :message="t.label" />
                </span>
                <span v-if="IsProbablyPhoneOrTablet(props.row) && !hostInternalDeviceIDs.has(props.row.id)">
                  <img src="images/Phone.png" height="20" width="20" style="opacity: 0.35" />
                  <q-tooltip>{{ kProbablyPhoneOrTablet }}</q-tooltip>
                </span>
              </q-td>
              <q-td :props="props" key="operatingSystem">
                <span v-for="(t, i) in ComputeOSIconURLList(
                  props.row.operatingSystem
                )" :key="i">
                  <img v-if="t.url" :src="t.url" height="20" width="20" />
                  <q-tooltip v-if="t.url">{{ t.label }}</q-tooltip>
                  <ReadOnlyTextWithHover v-if="!t.url" :message="t.label" />
                </span>
              </q-td>
              <q-td :props="props" key="manufacturerSummary">
                <ReadOnlyTextWithHover :message="props.row.manufacturerSummary" />
              </q-td>
              <q-td :props="props" key="lastSeenAt">
                <ReadOnlyTextWithHover v-if="props.row.seen?.Ever?.upperBound"
                  :message="DateTime.fromJSDate(props.row.seen.Ever.upperBound).toRelative()" />
              </q-td>
              <q-td :props="props" key="services">
                <span v-for="(s, i) in props.row.services" :key="i">
                  <span v-for="(t, i) in ComputeServiceTypeIconURLs([s.name])" :key="i">
                    <img v-if="t.url" :src="t.url" height="20" width="20" />
                    <q-tooltip v-if="t.url">{{ t.label }}</q-tooltip>
                    <ReadOnlyTextWithHover v-if="!t.url" :message="t.label" />
                  </span>
                </span>
              </q-td>
              <q-td :props="props" key="localAddresses">
                <ReadOnlyTextWithHover :message="props.row.localAddresses" />
              </q-td>
              <q-td :props="props" key="networksSummary">
                <span v-for="anw in GetAttachedNetworksAsNetworks(
                  props.row.attachedNetworks,
                  allAvailableNetworks
                )" :key="anw.id">
                  <ReadOnlyTextWithHover :message="GetNetworkName(anw)" :link="GetNetworkLink(anw)" />&nbsp;
                </span>
              </q-td>
              <q-td :props="props" key="expand">
                <div class="row no-wrap items-baseline">
                  <q-btn @click="rowClicked(props)" :icon="props.expand ? 'mdi-chevron-up' : 'mdi-chevron-down'" flat
                    round dense><q-tooltip>Toggle details expanded</q-tooltip></q-btn>
                  <Link2DetailsPage :link="'/#/device/' + props.row.id" />
                </div>
              </q-td>
            </q-tr>
            <q-tr v-if="props.expand" :props="props" class="q-virtual-scroll--with-prev">
              <q-td :colspan="fittingColumns.length">
                <DeviceDetails class="detailsSection z-top" :deviceId="props.row.id" :includeLinkToDetailsPage="true" />
              </q-td>
            </q-tr>
          </template>
        </q-table>
      </q-card-section>
    </q-card>
  </q-page>
</template>

<style lang="scss" scoped>
.detailsSection {
  white-space: normal; // a table's cells do not wrap
  margin-top: -6pt;
  margin-left: -6pt;
  margin-right: -6pt;
  box-shadow: 4px 4px 8px 4px rgba(0, 0, 0, 0.2);
}

.listCard {
  margin-top: 10px;
}

@media (min-width: 600px) {
  .listCard {
    margin-left: 10px;
  }
}

.cellNoScribble {
  text-overflow: ellipsis;
}

.itemList {
  margin-top: 10px;
}
</style>

<style lang="scss">
.listCard table {
  table-layout: fixed;
}
</style>
