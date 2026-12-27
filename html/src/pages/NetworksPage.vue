<script setup lang="ts">
import {
  onMounted,
  onUnmounted,
  nextTick,
  ref,
  computed,
  ComputedRef,
  watch,
} from 'vue';
import { useRoute, useRouter } from 'vue-router';
import { DateTime, Duration } from "luxon";
import { QTableColumn, useQuasar } from 'quasar';

import { IDevice } from 'src/models/device/IDevice';
import { INetwork } from 'src/models/network/INetwork';
import {
  GetNetworkName,
  GetNetworkCIDRs,
  FormatLocation,
  GetDeviceIDsInNetwork,
  GetDevicesForNetworkLink,
  SortNetworks,
  IsIdentifiedWithoutGatewayHardwareAddress,
  kIdentifiedWithoutGatewayHardwareAddress,
  kHostInternalNetwork,
} from 'src/models/network/Utils';
import { useFittingColumns } from 'src/utils/FittingColumns';
import { useViewOptions } from 'src/utils/ViewOptions';

// Components
import Search from 'src/components/Search.vue';
import PageOptions from 'src/components/PageOptions.vue';
import NetworkDetails from 'src/components/NetworkDetails.vue';
import ReadOnlyTextWithHover from 'src/components/ReadOnlyTextWithHover.vue';
import Link2DetailsPage from 'src/components/Link2DetailsPage.vue';

import { useNetStateStore } from 'src/stores/Net-State-store';
const $q = useQuasar();

const store = useNetStateStore();

const props = defineProps({
  selectedNetworkink: { type: String, required: false, default: null },
});

// A network seen this recently (an ISO duration) is active. Its last-seen time can be most of a minute old while it is in
// use - WTF rolls up what it sees in the background, and this page polls - so well above that
const kActiveWithin = 'PT3.9M';

let polling: undefined | NodeJS.Timeout;
var expanded: any[] = [];

// How this page was last viewed - its columns, sort and search - kept in this browser
const pageUserOptions = useViewOptions('Networks-Page-User-Options', {
  VisibleColumns: [
    'name',
    'CIDRs',
    'active',
    'status',
    'location',
    'internetInfo',
    'devices',
    'expand',
  ],
  SortBy: null as string | null,
  SortDescending: false,
  HostInternal: 'Hidden' as 'Hidden' | 'Shown' | 'Only', // networks inside one computer: docker's, a VM's host-only
  Seen: kActiveWithin as string | null, // an ISO duration: seen within it, or (if negative) not seen within it; null: ever
  Search: '',
  OptionsPinned: false, // its options stay open (PageOptions)
});

function filterAllowAllServices() {
  return selectedServices.length === selectableServices.value.length;
}

function selectServicesFilter_icon() {
  if (filterAllowAllServices()) {
    return 'mdi-close-box';
  }
  if (selectedServices.length > 0 && !filterAllowAllServices()) {
    return 'mdi-minus-box';
  }
  return 'mdi-checkbox-blank-outline';
}

function selectServicesFilter_ToggleSelectAll() {
  nextTick(() => {
    if (filterAllowAllServices()) {
      selectedServices = [];
    } else {
      selectedServices = selectableServices.value.map((x) => x.value);
    }
  });
}

const selectableNetworks = computed<object[]>(() => {
  const r: object[] = [
    {
      title: 'Any',
      value: null,
    },
  ];
  allAvailableNetworks.value.forEach((n) => {
    r.push({
      title: GetNetworkName(n),
      value: n.id,
    });
  });
  return r;
});
let selectedNetworkCurrent: string | undefined = undefined;

const selectableServices = ref<Array<{ text: string; value: string }>>([
  {
    text: 'Other',
    value: 'other',
  },
  {
    text: 'Print',
    value: 'print',
  },
  {
    text: 'RDP (Remote Desktop)',
    value: 'rdp',
  },
  {
    text: 'SSH',
    value: 'ssh',
  },
  {
    text: 'SMB (Windows Network FS)',
    value: 'smb',
  },
  {
    text: 'Web (HTTP/HTTPS)',
    value: 'web',
  },
]);

var selectedServices: string[] = selectableServices.value.map((x) => x.value);

function rowClicked(props: { expand: boolean }) {
  props.expand = !props.expand;
}

let allAvailableNetworks: ComputedRef<INetwork[]> = computed(
  () => store.getAvailableNetworks
);

function mkTblHdr_(o: {
  name: string;
  field?: string;
  classes?: string;
  align?: 'left' | 'center' | 'right';
  sortable?: boolean;
  headerClasses?: string;
  label: string;
  headerStyle?: string;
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
const headers = ref([
  mkTblHdr_({
    name: 'name',
    label: 'Name',
    headerStyle: 'width: 20%; ',
  }),
  mkTblHdr_({
    name: 'CIDRs',
    label: 'CIDRs',
    headerStyle: 'width: 10%; ',
  }),
  mkTblHdr_({
    name: 'active',
    label: 'Active',
    align: 'left',
    headerStyle: 'width: 10%; ',
  }),
  mkTblHdr_({
    name: 'status',
    label: 'Status',
    headerStyle: 'width: 10%; ',
  }),
  mkTblHdr_({
    name: 'location',
    label: 'Location',
    headerStyle: 'width: 20%; ',
  }),
  mkTblHdr_({
    name: 'internetInfo',
    label: 'Internet',
    headerStyle: 'width: 20%; ',
  }),
  mkTblHdr_({
    name: 'devices',
    label: 'Devices',
    headerStyle: 'width: 10%; ',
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
    { name: 'name', minWidth: 120 },
    { name: 'expand', minWidth: 87 },
    { name: 'status', minWidth: 65 },
    { name: 'devices', minWidth: 70 },
    { name: 'location', minWidth: 110 },
    { name: 'internetInfo', minWidth: 120 },
    { name: 'CIDRs', minWidth: 90 },
    { name: 'active', minWidth: 60 },
  ]
);

const route = useRoute();
const router = useRouter();

let allDevices: ComputedRef<IDevice[]> = computed(() => store.getDevices);

let allNetworks: ComputedRef<INetwork[]> = computed(
  () => store.getAvailableNetworks
);

// Which networks are host-internal takes their interfaces' details: fetch the ones not here yet
watch(allNetworks, (n) => store.fetchMissingInterfacesOf(n), {
  immediate: true,
});

let filtered: ComputedRef<boolean> = computed(
  () =>
    pageUserOptions.value.Search != '' ||
    pageUserOptions.value.HostInternal === 'Only' ||
    nHiddenHostInternal.value > 0 ||
    pageUserOptions.value.Seen !== null // so as the page starts, too: Active now
);

function clearFilter() {
  selectedNetworkCurrent = undefined;
  pageUserOptions.value.Seen = null;
  selectedServices = selectableServices.value.map((x) => x.value);
  pageUserOptions.value.Search = '';
  pageUserOptions.value.HostInternal = 'Shown';
}

// Whether n was last seen in the timeframe seen (as pageUserOptions' Seen)
function seenIn(n: INetwork, seen: string | null): boolean {
  if (seen === null) {
    return true;
  }
  if (n.seen?.upperBound == null) {
    return false;
  }
  const agoMS = Date.now() - new Date(n.seen.upperBound).getTime();
  const seenMS = Duration.fromISO(seen).as('milliseconds');
  return seenMS > 0 ? agoMS <= seenMS : agoMS >= -seenMS;
}

// how many networks Active now leaves out
const nHiddenInactive = computed<number>(() =>
  pageUserOptions.value.Seen === kActiveWithin
    ? allNetworks.value.filter((n) => !seenIn(n, kActiveWithin)).length
    : 0
);

const selectableTimeframes = computed(() => [
  {
    label:
      nHiddenInactive.value > 0
        ? `Active now (${nHiddenInactive.value} hidden)`
        : 'Active now',
    value: kActiveWithin,
  },
  { label: 'Last Hour', value: 'PT1H' },
  { label: 'Last Day', value: 'P1D' },
  { label: 'Ever', value: null },
  { label: '>15 Min Ago', value: '-PT15M' },
  { label: '>1 Day Ago', value: '-P1D' },
]);

// how many networks are left out as host-internal
const nHiddenHostInternal = computed<number>(() =>
  pageUserOptions.value.HostInternal === 'Hidden'
    ? allNetworks.value.filter((n) => store.isHostInternalNetwork(n.id)).length
    : 0
);

const selectableHostInternal = computed<object[]>(() => [
  {
    label:
      nHiddenHostInternal.value > 0
        ? `Hidden (${nHiddenHostInternal.value})`
        : 'Hidden',
    value: 'Hidden',
  },
  { label: 'Shown', value: 'Shown' },
  { label: 'Only these', value: 'Only' },
]);

// for a list left empty: what the filters the page starts with leave out
const whatIsHidden = computed<string>(() =>
  [
    nHiddenInactive.value > 0
      ? `${nHiddenInactive.value} not seen in the last few minutes`
      : '',
    nHiddenHostInternal.value > 0
      ? `${nHiddenHostInternal.value} host-internal`
      : '',
  ]
    .filter((s) => s !== '')
    .join(', ')
);

function showHidden() {
  pageUserOptions.value.Seen = null;
  pageUserOptions.value.HostInternal = 'Shown';
}

const loading = computed<boolean>(
  // could use numberOfOutstandingLoadRequests or numberOfTimesLoaded depending if we want to show when 'reloading'
  () => store.getLoading_Networks.numberOfOutstandingLoadRequests > 0
);

let filteredExtendedNetworks: ComputedRef<object[]> = computed(() => {
  const result: object[] = [];
  const search = pageUserOptions.value.Search;
  const hostInternal = pageUserOptions.value.HostInternal;
  SortNetworks(allNetworks.value).forEach((i: INetwork) => {
    if (
      hostInternal !== 'Shown' &&
      store.isHostInternalNetwork(i.id) !== (hostInternal === 'Only')
    ) {
      return;
    }
    if (!seenIn(i, pageUserOptions.value.Seen)) {
      return;
    }
    let lastSeenStr = DateTime.fromJSDate(i.seen?.upperBound).toRelative();
    let statusStr = '?';
    if (seenIn(i, kActiveWithin)) {
      lastSeenStr = 'active';
      statusStr = 'healthy'; // tmphack
    }
    const r: any = {
      ...i,
      name: GetNetworkName(i),
      CIDRs: GetNetworkCIDRs(i),
      active: lastSeenStr,
      internetInfo:
        (i.gateways == null ? '' : i.gateways.join(', ')) +
        (i.internetServiceProvider == null
          ? ' '
          : ' (' + i.internetServiceProvider.name + ')'),
      devices: GetDeviceIDsInNetwork(i, allDevices.value).length,
      status: statusStr,
      location: FormatLocation(i.geographicLocation) ?? '?',
    };
    if (
      search === '' ||
      JSON.stringify(r).toLowerCase().includes(search.toLowerCase())
    ) {
      // console.log("MATCH: this.search=", this.search, " and r=", JSON.stringify(r));
      result.push(r);
    } else {
      // console.log("NO MATCH: this.search=", this.search, " and r=", JSON.stringify(r));
    }
  });
  // use the default sort from API-Server for now...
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
    selectedNetworkCurrent = s;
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
  }, 15 * 1000);
});

onUnmounted(() => {
  clearInterval(polling);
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
    :nItemsSelected="filteredExtendedNetworks.length" :nTotalItems="allNetworks.length" itemsName="networks"
    @clearFilter="clearFilter">
    <template #filters>
      <q-select dense hide-details="true" :options="selectableTimeframes" v-model="pageUserOptions.Seen" label="Seen"
        emit-value map-options style="min-width: 150px" dark :options-dark="false">
        <q-tooltip>When each network was last seen. Active now: in the last few minutes</q-tooltip>
      </q-select>
      <q-select dense hide-details="true" :options="selectableHostInternal" v-model="pageUserOptions.HostInternal"
        label="Host-internal" emit-value map-options style="min-width: 120px" dark :options-dark="false">
        <q-tooltip>Networks inside one computer: docker's, a virtual machine's host-only network</q-tooltip>
      </q-select>
      <Search v-model:searchFor="pageUserOptions.Search" />
    </template>
    <template #shown>
      <q-select v-model="pageUserOptions.VisibleColumns" multiple dense options-dense
        :display-value="$q.lang.table.columns" emit-value map-options :options="withRoomNoted(headers)" option-value="name"
        style="min-width: 150px" label="Shown" dark :options-dark="false" />
    </template>
  </PageOptions>
  <q-page padding class="justify-center row">
    <q-card class="pageCard listCard col-12 col-sm-11">
      <q-card-section>
        <div class="row text-h5">Networks</div>
        <q-resize-observer @resize="(size) => (listWidth = size.width)" />
        <q-table table-class="itemList" :rows="filteredExtendedNetworks" :columns="withWidths(headers)" row-key="id" dense
          separator="none" :visible-columns="fittingColumns" v-model:pagination="pagination" hide-bottom
          :loading="loading" flat>
          <template v-slot:body="props">
            <q-tr :props="props">
              <q-td :props="props" key="name">
                <q-icon v-if="IsIdentifiedWithoutGatewayHardwareAddress(props.row)" name="mdi-alert-outline"
                  color="warning" size="xs" class="q-mr-xs">
                    <q-tooltip>{{ kIdentifiedWithoutGatewayHardwareAddress }}</q-tooltip>
                  </q-icon>
                <q-icon v-if="store.isHostInternalNetwork(props.row.id)" name="mdi-cube-outline" size="xs"
                  class="q-mr-xs hostInternalMark"><q-tooltip>{{ kHostInternalNetwork }}</q-tooltip></q-icon>
                <ReadOnlyTextWithHover :message="props.row.name" :link="'/#/network/' + props.row.id" />
              </q-td>
              <q-td :props="props" key="CIDRs">
                <ReadOnlyTextWithHover :message="props.row.CIDRs" />
              </q-td>
              <q-td :props="props" key="active">
                <ReadOnlyTextWithHover :message="props.row.active" />
              </q-td>
              <q-td :props="props" key="status">
                <ReadOnlyTextWithHover :message="props.row.status" />
              </q-td>
              <q-td :props="props" key="location">
                <ReadOnlyTextWithHover :message="props.row.location" />
              </q-td>
              <q-td :props="props" key="internetInfo">
                <ReadOnlyTextWithHover :message="props.row.internetInfo" />
              </q-td>
              <q-td :props="props" key="devices">
                <a :href="GetDevicesForNetworkLink(props.row.id)">{{
                  props.row.devices
                }}</a>
              </q-td>
              <q-td :props="props" key="manufacturerSummary">
                <ReadOnlyTextWithHover :message="props.row.manufacturerSummary" />
              </q-td>
              <q-td :props="props" key="expand">
                <div class="row no-wrap items-baseline">
                  <q-btn :icon="props.expand ? 'mdi-chevron-up' : 'mdi-chevron-down'" flat round dense @click="rowClicked(props)">
                    <q-tooltip>Toggle details expanded</q-tooltip>
                  </q-btn>
                  <Link2DetailsPage :link="'/#/network/' + props.row.id" />
                </div>
              </q-td>
            </q-tr>
            <q-tr v-if="props.expand" :props="props">
              <q-td :colspan="fittingColumns.length">
                <NetworkDetails class="detailsSection z-top" :networkId="props.row.id" />
              </q-td>
            </q-tr>
          </template>
        </q-table>
        <div v-if="filteredExtendedNetworks.length === 0 && whatIsHidden !== ''" class="q-pa-sm text-grey-8">
          No network to show. Hidden: {{ whatIsHidden }}.
          <a href="#" @click.prevent="showHidden">Show all</a>
        </div>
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
