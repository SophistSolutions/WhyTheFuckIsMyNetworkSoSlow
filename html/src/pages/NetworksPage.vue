<script setup lang="ts">
import {
  onMounted,
  onUnmounted,
  nextTick,
  ref,
  computed,
  ComputedRef,
} from 'vue';
import { useRoute, useRouter } from 'vue-router';
import { DateTime } from "luxon";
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
} from 'src/models/network/Utils';
import { useViewOptions } from 'src/utils/ViewOptions';

// Components
import Search from 'src/components/Search.vue';
import ClearButton from 'src/components/ClearButton.vue';
import NetworkDetails from 'src/components/NetworkDetails.vue';
import ReadOnlyTextWithHover from 'src/components/ReadOnlyTextWithHover.vue';
import Link2DetailsPage from 'src/components/Link2DetailsPage.vue';
import FilterSummaryMessage from 'src/components/FilterSummaryMessage.vue';

import { useNetStateStore } from 'src/stores/Net-State-store';
const $q = useQuasar();

const store = useNetStateStore();

const props = defineProps({
  selectedNetworkink: { type: String, required: false, default: null },
});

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
  Search: '',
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

const selectableTimeframes = ref<object[]>([
  {
    title: 'Ever',
    value: null,
  },
  {
    title: 'Last Few Minutes',
    value: 'PT3.9M',
  },
  {
    title: 'Last Hour',
    value: 'PT1H',
  },
  {
    title: 'Last Day',
    value: 'P1D',
  },
  {
    title: '>15 Min Ago',
    value: '-PT15M',
  },
  {
    title: '>1 Day Ago',
    value: '-P1D',
  },
]);
let selectedTimeframe: string | undefined = undefined;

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

const route = useRoute();
const router = useRouter();

let allDevices: ComputedRef<IDevice[]> = computed(() => store.getDevices);

let allNetworks: ComputedRef<INetwork[]> = computed(
  () => store.getAvailableNetworks
);

let filtered: ComputedRef<boolean> = computed(
  () => pageUserOptions.value.Search != ''
);

function clearFilter() {
  selectedNetworkCurrent = undefined;
  selectedTimeframe = undefined;
  selectedServices = selectableServices.value.map((x) => x.value);
  pageUserOptions.value.Search = '';
}

const loading = computed<boolean>(
  // could use numberOfOutstandingLoadRequests or numberOfTimesLoaded depending if we want to show when 'reloading'
  () => store.getLoading_Networks.numberOfOutstandingLoadRequests > 0
);

let filteredExtendedNetworks: ComputedRef<object[]> = computed(() => {
  const result: object[] = [];
  const search = pageUserOptions.value.Search;
  SortNetworks(allNetworks.value).forEach((i: INetwork) => {
    let lastSeenStr = DateTime.fromJSDate(i.seen?.upperBound).toRelative();
    let statusStr = '?';
    if (
      i.seen?.upperBound != null &&
      DateTime.now().diff(DateTime.fromJSDate(i.seen?.upperBound), 'seconds').seconds < 60
    ) {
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

// See https://github.com/storybookjs/storybook/issues/17954 for why we need this hack
var addHeaderSectionBugWorkaround = ref(false);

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

  addHeaderSectionBugWorkaround.value = true;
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
  <Teleport to="#CHILD_HEADER_SECTION" v-if="addHeaderSectionBugWorkaround">
    <q-toolbar class="justify-between secondary-toolbar">
      <Search v-model:searchFor="pageUserOptions.Search" />
      <FilterSummaryMessage dense :filtered="filtered" :nItemsSelected="filteredExtendedNetworks.length"
        :nTotalItems="allNetworks?.length" itemsName="networks" />
      <ClearButton v-if="filtered" @click="clearFilter" />
    </q-toolbar>
    <q-toolbar class="justify-between secondary-toolbar">
      <q-select v-model="pageUserOptions.VisibleColumns" multiple dense options-dense
        :display-value="$q.lang.table.columns" emit-value map-options :options="headers" option-value="name"
        style="min-width: 150px" label="Shown" dark :options-dark="false" />
    </q-toolbar>
  </Teleport>
  <q-page padding class="justify-center row">
    <q-card class="pageCard listCard col-11">
      <q-card-section>
        <div class="row text-h5">Networks</div>
        <q-table table-class="itemList" :rows="filteredExtendedNetworks" :columns="headers" row-key="id" dense
          separator="none" :visible-columns="pageUserOptions.VisibleColumns" v-model:pagination="pagination" hide-bottom
          :loading="loading" flat>
          <template v-slot:body="props">
            <q-tr :props="props">
              <q-td :props="props" key="name">
                <q-icon v-if="IsIdentifiedWithoutGatewayHardwareAddress(props.row)" name="mdi-alert-outline"
                  color="warning" size="xs" class="q-mr-xs" :title="kIdentifiedWithoutGatewayHardwareAddress" />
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
                  <q-btn :icon="props.expand ? 'mdi-chevron-up' : 'mdi-chevron-down'" flat round dense
                    title="Toggle details expanded" @click="rowClicked(props)"></q-btn>
                  <Link2DetailsPage :link="'/#/network/' + props.row.id" />
                </div>
              </q-td>
            </q-tr>
            <q-tr v-if="props.expand" :props="props">
              <q-td :colspan="pageUserOptions.VisibleColumns.length">
                <NetworkDetails class="detailsSection z-top" :networkId="props.row.id" />
              </q-td>
            </q-tr>
          </template>
        </q-table>
      </q-card-section>
    </q-card>
  </q-page>
</template>

<style lang="scss" scoped>
// Based on .q-layout__section--marginal
.secondary-toolbar {
  background-color: var(--q-primary);
  color: #fff;
}

.detailsSection {
  margin-top: -6pt;
  margin-left: -6pt;
  margin-right: -6pt;
  box-shadow: 4px 4px 8px 4px rgba(0, 0, 0, 0.2);
}

.listCard {
  margin-top: 10px;
  margin-left: 10px;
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
