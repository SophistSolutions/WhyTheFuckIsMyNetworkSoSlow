<script setup lang="ts">
/**
 *  The Settings page. The settings kept in the database - what to measure, and how often - are edited here, and saved
 *  with Save (GET and PUT /api/v1/settings); this instance's, from AppSettings.json, are shown read-only
 *  (GET /api/v1/settings/instance). Parts marked Planned are not built: their controls show the planned defaults, disabled.
 */
import { useQuasar } from 'quasar';
import { computed, onMounted, reactive, ref } from 'vue';

import HostText from 'components/HostText.vue';
import { IInstanceSettings, ISettings } from 'src/models/ISettings';
import { IDevice } from 'src/models/device/IDevice';
import {
  fetchAllDevices,
  fetchInstanceSettings,
  fetchRecentMeasurements,
  fetchSettings,
  putSettings,
} from 'src/proxy/API';
import { PluralizeNoun } from 'src/utils/Linguistics';
import { fetchHost } from 'src/utils/Measurements';
import { useViewOptions } from 'src/utils/ViewOptions';
import {
  kDefaultPublicHosts,
  kDefaultPublicHostsIPv6,
  kPublicHostOperators,
  PublicHostsLastProbed,
} from 'src/utils/PublicHosts';

const $q = useQuasar();

// Where a setting is kept
type KeptIn_ = 'instance' | 'database' | 'browser';
const kKeptIn_: Record<KeptIn_, { icon: string; text: string }> = {
  instance: {
    icon: 'mdi-application-cog-outline',
    text: 'AppSettings.json, on the machine the WTF agent runs on - read-only on this page',
  },
  database: {
    icon: 'mdi-database-outline',
    text: 'the database (shared with other WTF agents, later)',
  },
  browser: { icon: 'mdi-web', text: 'this browser' },
};

interface IMeasurementKind_ {
  name: string;
  explanation: string;
  field?:
    | 'gateways'
    | 'isp'
    | 'internet'
    | 'dns'
    | 'watchedDevices'
    | 'wifi'
    | 'traffic'; // none: planned
}
const kProbes_: IMeasurementKind_[] = [
  {
    name: 'Gateway',
    explanation:
      "Round-trip time and loss to each network's router - and over each link, where {host} has several to one network (e.g. wired and Wi-Fi).",
    field: 'gateways',
  },
  {
    name: 'ISP',
    explanation:
      "The ISP's first router - the first public address past yours, so past an ISP's own router in the house too: the ISP's line. Noisy: routers answer such probes last.",
    field: 'isp',
  },
  {
    name: 'Internet',
    explanation:
      "The public hosts below - three operators, so one's bad day is not taken for the network's.",
    field: 'internet',
  },
  {
    name: 'DNS',
    explanation:
      "How long {host}'s DNS lookups take: a few names made up in well-known domains (e.g. github.io), which no cache knows, and a few popular ones (e.g. www.google.com), often cached.",
    field: 'dns',
  },
  {
    name: 'Watched devices',
    explanation:
      'The devices you watch, each from its own page (its Details tab) - at the addresses each has now.',
    field: 'watchedDevices',
  },
];
const kReadFromOS_: IMeasurementKind_[] = [
  {
    name: 'Wi-Fi',
    explanation: "Signal quality and link rates of {host}'s Wi-Fi.",
    field: 'wifi',
  },
  {
    name: 'Traffic',
    explanation:
      "{host}'s bytes in and out of each interface, its errors and drops, and TCP retransmits. Windows and Linux, for now.",
    field: 'traffic',
  },
];

// the divisors of an hour, so intervals start on UTC boundaries
const kIntervalMinutesChoices_ = [1, 2, 3, 4, 5, 6, 10, 12, 15, 20, 30, 60];

// The settings as stored, and as being edited
const saved = ref<ISettings | undefined>();
const edited = ref<ISettings | undefined>();
const instance = ref<IInstanceSettings | undefined>();
const loadError = ref<string | undefined>();
const saving = ref(false);
// the devices watched - none until all the devices are fetched (not cheap: after the settings)
const watchedDevices = ref<IDevice[] | undefined>();
const host = ref<{ id: string; name: string } | undefined>(); // the machine WTF runs on

function copy_<T>(v: T): T {
  return JSON.parse(JSON.stringify(v)) as T;
}

onMounted(async () => {
  void fetchHost().then((h) => (host.value = h));
  try {
    const [s, i] = await Promise.all([
      fetchSettings(),
      fetchInstanceSettings(),
    ]);
    saved.value = s;
    edited.value = copy_(s);
    instance.value = i;
  } catch (e) {
    loadError.value = e instanceof Error ? e.message : String(e);
  }
  showPublicHostsMode();
  const own = saved.value?.measurements;
  if (own?.automaticPublicHosts) {
    fetchRecentMeasurements()
      .then(
        (r) =>
          (chosenHosts.value = PublicHostsLastProbed(r)?.filter(
            (h) => !own.publicHosts.includes(h)
          ))
      )
      .catch(() => undefined); // the page only does not name them
  }
  try {
    watchedDevices.value = (await fetchAllDevices())
      .filter((d) => d.userOverrides?.watch)
      .sort((a, b) => a.name.localeCompare(b.name));
  } catch {
    watchedDevices.value = [];
  }
});

const m = computed(() => edited.value?.measurements);

const dirty = computed(
  () =>
    saved.value !== undefined &&
    edited.value !== undefined &&
    JSON.stringify(saved.value) !== JSON.stringify(edited.value)
);

async function save() {
  if (edited.value === undefined) {
    return;
  }
  saving.value = true;
  try {
    const s = await putSettings(edited.value);
    saved.value = s;
    edited.value = copy_(s);
    $q.notify({
      type: 'positive',
      message: 'Saved - in effect from the next interval',
    });
  } catch (e) {
    $q.notify({
      type: 'negative',
      message: `Not saved: ${e instanceof Error ? e.message : String(e)}`,
    });
  } finally {
    saving.value = false;
  }
}
function discard() {
  if (saved.value !== undefined) {
    edited.value = copy_(saved.value);
    showPublicHostsMode();
  }
}

// A q-input of type number gives a string, a number or null
function toCount_(v: string | number | null, min: number): number {
  const n = typeof v === 'number' ? v : Number.parseFloat(v ?? '');
  return Number.isFinite(n) && n >= min ? Math.round(n) : min;
}
function toSeconds_(v: string | number | null, min: number): number {
  const n = typeof v === 'number' ? v : Number.parseFloat(v ?? '');
  return Number.isFinite(n) && n >= min ? n : min;
}

// Public hosts: those WTF chooses, the user's own too, or only the user's own
type PublicHostsMode_ = 'automatic' | 'both' | 'own';
const chosenHosts = ref<string[] | undefined>(); // those WTF chose last - undefined if not known: only the user's own were probed
const chosenHostsText = computed(() =>
  chosenHosts.value
    ?.map((h) =>
      kPublicHostOperators[h] ? `${kPublicHostOperators[h]} (${h})` : h
    )
    .join(', ')
);
const publicHostsMode = ref<PublicHostsMode_>('automatic'); // not computed: 'both' starts with none of the user's own
let ownLists_: Partial<Record<PublicHostsMode_, string[]>> = {}; // each mode's as last edited, to come back to
// as the settings have it
function showPublicHostsMode() {
  publicHostsMode.value = !m.value?.automaticPublicHosts
    ? 'own'
    : m.value.publicHosts.length > 0
    ? 'both'
    : 'automatic';
  ownLists_ = {};
}
function setPublicHostsMode(mode: PublicHostsMode_) {
  if (m.value !== undefined) {
    ownLists_[publicHostsMode.value] = m.value.publicHosts;
    publicHostsMode.value = mode;
    m.value.automaticPublicHosts = mode !== 'own';
    m.value.publicHosts = [
      ...(ownLists_[mode] ??
        // only their own: to start from, those probed now
        (mode === 'own'
          ? new Set([
              ...(chosenHosts.value ?? kDefaultPublicHosts),
              ...m.value.publicHosts,
            ])
          : [])),
    ];
  }
}

// IPv4 addresses, as Stroika's Ping is (v3.0d25)
const kIPv4_ =
  /^(25[0-5]|2[0-4]\d|1\d\d|[1-9]?\d)(\.(25[0-5]|2[0-4]\d|1\d\d|[1-9]?\d)){3}$/;
const newPublicHost = ref('');
const listedChosenHosts = computed(() =>
  publicHostsMode.value === 'both' ? chosenHosts.value ?? [] : []
);
const newPublicHostError = computed((): string | undefined => {
  const h = newPublicHost.value.trim();
  if (h === '') {
    return undefined;
  }
  if (!kIPv4_.test(h)) {
    return 'An IPv4 address, for now - like 1.1.1.1';
  }
  if (listedChosenHosts.value.includes(h) || m.value?.publicHosts.includes(h)) {
    return 'Already in the list';
  }
  return undefined;
});
const canAddPublicHost = computed(
  () =>
    newPublicHost.value.trim() !== '' && newPublicHostError.value === undefined
);
function addPublicHost() {
  if (canAddPublicHost.value) {
    m.value?.publicHosts.push(newPublicHost.value.trim());
    newPublicHost.value = '';
  }
}
function removePublicHost(h: string) {
  if (m.value !== undefined) {
    m.value.publicHosts = m.value.publicHosts.filter((x) => x !== h);
  }
}
const publicHostCount = computed(() =>
  m.value?.internet
    ? (m.value.automaticPublicHosts ? kDefaultPublicHosts.length : 0) + // it chooses as many as it prefers
      m.value.publicHosts.length
    : 0
);

// What the schedule costs, in words
const probeTargets = computed((): string[] => {
  const result: string[] = [];
  if (m.value?.gateways) {
    result.push('the gateway');
  }
  if (m.value?.isp) {
    result.push("the ISP's router");
  }
  const nHosts = publicHostCount.value;
  if (nHosts > 0) {
    result.push(`${nHosts} ${PluralizeNoun('public host', nHosts)}`);
  }
  return result;
});
const probeTargetCount = computed(
  () =>
    (m.value?.gateways ? 1 : 0) + (m.value?.isp ? 1 : 0) + publicHostCount.value
);
const burstSeconds = computed(() => {
  if (m.value === undefined) {
    return 0;
  }
  const s =
    (m.value.probesPerBurst - 1) * m.value.probeSpacingSeconds +
    m.value.probeTimeoutSeconds;
  return Math.round(s * 10) / 10;
});
const probePacketsSummary = computed(() => {
  if (m.value === undefined) {
    return '';
  }
  const packets = probeTargetCount.value * m.value.probesPerBurst;
  if (packets === 0) {
    return 'No probes are sent.';
  }
  const minutes = m.value.intervalMinutes;
  const every = minutes === 1 ? 'every minute' : `every ${minutes} minutes`;
  const perHour = Math.round((packets * 60) / minutes);
  const packetsText = `${packets.toLocaleString()} small ${PluralizeNoun(
    'packet',
    packets
  )}`;
  return `About ${packetsText} ${every} - ${perHour.toLocaleString()} an hour.`;
});
const probeTargetsSummary = computed(() => {
  const n = probeTargetCount.value;
  const probes = m.value?.probesPerBurst ?? 0;
  const probesText = `${probes} ${PluralizeNoun('probe', probes)}`;
  const targetsText = `${n} ${PluralizeNoun('target', n)}`;
  return `${probesText} to each of ${targetsText}: ${probeTargets.value.join(
    ', '
  )}.`;
});
const burstSummary = computed(() => {
  const lossStep = 100 / (m.value?.probesPerBurst ?? 1);
  const lossStepText = Number.isInteger(lossStep)
    ? `${lossStep}%`
    : `${lossStep.toFixed(1)}%`;
  return `A burst takes about ${burstSeconds.value} s; it sees loss in ${lossStepText} steps.`;
});
const burstOutlastsInterval = computed(
  () =>
    m.value !== undefined && burstSeconds.value >= m.value.intervalMinutes * 60
);
const canSave = computed(
  () => dirty.value && !burstOutlastsInterval.value && !saving.value
);

// Aging (Design.md, "Aging"): coarsen time, never keys. Planned: shown with its planned defaults, not saved
const kHourlyRowsKeptChoices_ = [
  'forever',
  'for 5 years',
  'for 2 years',
  'for 1 year',
];
const aging = reactive({
  enabled: true,
  measurements: {
    fiveMinuteRowsWeeks: 4,
    hourlyRowsKept: kHourlyRowsKeptChoices_[0],
  },
  badPeriods: { lossPercent: 10, timesUsualRoundTrip: 3, keptMonths: 12 },
  history: { fiveMinuteWeeks: 4, firstAndLastSeenAfterMonths: 12 },
  forgetUnseenAfterDays: 90,
});

// About 200 KB a day of measurements on a typical host, at 5-minute intervals (Design.md); an hourly row replaces 12
// 5-minute rows
const measurementKBPerDay = computed(
  () => (200 * 5) / (m.value?.intervalMinutes ?? 5)
);
function measurementsMBAfter_(years: number): number {
  const kbPerDay = measurementKBPerDay.value;
  const days = 365 * years;
  const keptYears =
    Number.parseInt(aging.measurements.hourlyRowsKept.replace(/\D/g, '')) ||
    Infinity;
  const keptDays = Math.min(days, 365 * keptYears);
  const detailDays = Math.min(
    keptDays,
    aging.measurements.fiveMinuteRowsWeeks * 7
  );
  return (detailDays * kbPerDay + ((keptDays - detailDays) * 200) / 12) / 1000;
}
const measurementsSizeSummary = computed(() => {
  const one = Math.round(measurementsMBAfter_(1));
  const five = Math.round(measurementsMBAfter_(5));
  const withoutAgingOne = Math.round((365 * measurementKBPerDay.value) / 1000);
  return `Measurements would take about ${one} MB after a year, ${five} MB after five (without aging, ${withoutAgingOne} and ${
    withoutAgingOne * 5
  } MB), plus a little for bad periods.`;
});

const sharing = reactive({ findOnLAN: true });
// The page's tabs - one per card, and All for every card at once
type Tab_ =
  | 'measurements'
  | 'aging'
  | 'sharing'
  | 'instance'
  | 'display'
  | 'all';
const kTabs_: { name: Tab_; label: string }[] = [
  { name: 'measurements', label: 'Measurements' },
  { name: 'aging', label: 'Aging' },
  { name: 'sharing', label: 'Sharing' },
  { name: 'instance', label: 'This WTF agent' },
  { name: 'display', label: 'Display' },
  { name: 'all', label: 'All' },
];
// The tab last shown - kept in this browser
const pageUserOptions = useViewOptions('Settings-Page-User-Options', {
  Tab: 'measurements' as Tab_,
});
if (!kTabs_.some((t) => t.name === pageUserOptions.value.Tab)) {
  pageUserOptions.value.Tab = 'measurements';
}
function shows_(tab: Tab_): boolean {
  return (
    pageUserOptions.value.Tab === tab || pageUserOptions.value.Tab === 'all'
  );
}

// What each page remembers of how it was last viewed (useViewOptions)
const kRememberedViews_: { page: string; what: string }[] = [
  {
    page: 'The left panel',
    what: 'Open or closed - in a wide window: in a narrow one it covers the page, so it starts closed',
  },
  { page: 'Home', what: 'Which layer is on top, and what is shown of each' },
  {
    page: 'Devices',
    what: "Columns, sort and filters - a link to a network's devices sets them",
  },
  { page: 'Networks', what: 'Columns, sort and search' },
  { page: 'Device', what: 'Its Show checkboxes, for every device' },
  { page: 'Measurements', what: 'The tab shown, and the statistic charted' },
  { page: 'Settings', what: 'The tab shown' },
];
</script>

<template>
  <q-page class="q-pa-md">
    <div class="settingsColumn">
      <div class="pageTitle text-h5">Settings</div>
      <q-tabs
        v-model="pageUserOptions.Tab"
        dense
        no-caps
        align="left"
        active-color="primary"
        indicator-color="primary"
        class="pageTabs text-grey-8"
      >
        <q-tab
          v-for="t in kTabs_"
          :key="t.name"
          :name="t.name"
          :label="t.label"
        />
      </q-tabs>
      <q-separator class="pageTabs tabsSeparator" />

      <q-banner v-if="loadError" rounded class="errorBanner">
        <template v-slot:avatar>
          <q-icon name="mdi-alert-outline" color="negative" />
        </template>
        Could not load the settings: {{ loadError }}
      </q-banner>
      <div v-else-if="!m" class="row justify-center q-pa-lg">
        <q-spinner size="2em" />
      </div>

      <template v-if="m">
        <!--Measurements-->
        <q-card v-if="shows_('measurements')" class="pageCard settingsCard">
          <q-card-section class="q-pb-sm">
            <div class="text-h6">Measurements</div>
            <div class="keptIn">
              <q-icon :name="kKeptIn_.database.icon" /> Kept in:
              {{ kKeptIn_.database.text }}
            </div>
          </q-card-section>
          <q-separator />

          <q-card-section>
            <div class="subHeading">What to measure</div>
            <q-list>
              <q-item-label header class="listHeader">
                Probes - sent over the network
              </q-item-label>
              <q-item
                v-for="k in kProbes_"
                :key="k.name"
                tag="label"
                dense
                :disable="!k.field"
              >
                <q-item-section>
                  <q-item-label>
                    {{ k.name }}
                    <q-badge
                      v-if="!k.field"
                      outline
                      color="deep-orange-9"
                      label="Planned"
                    />
                  </q-item-label>
                  <q-item-label caption
                    ><HostText :text="k.explanation" :host="host"
                  /></q-item-label>
                </q-item-section>
                <q-item-section side>
                  <q-toggle v-if="k.field" v-model="m[k.field]" />
                  <q-toggle v-else :model-value="true" disable />
                </q-item-section>
              </q-item>
              <q-item-label header class="listHeader">
                <HostText
                  text="Read from {host}'s operating system - no network traffic"
                  :host="host"
                />
              </q-item-label>
              <q-item v-for="k in kReadFromOS_" :key="k.name" tag="label" dense>
                <q-item-section>
                  <q-item-label>{{ k.name }}</q-item-label>
                  <q-item-label caption
                    ><HostText :text="k.explanation" :host="host"
                  /></q-item-label>
                </q-item-section>
                <q-item-section side>
                  <q-toggle v-if="k.field" v-model="m[k.field]" />
                </q-item-section>
              </q-item>
            </q-list>
          </q-card-section>

          <q-card-section :class="{ faded: !m.internet }">
            <div class="subHeading">
              <span
                >Public hosts
                <q-icon name="mdi-information-outline" class="text-grey-7" />
                <q-tooltip max-width="26em">
                  Hosts on the internet that WTF pings, to judge how well the
                  internet is working from
                  {{ host?.name ?? 'the machine WTF runs on' }}.
                </q-tooltip></span
              >
            </div>
            <div class="row q-gutter-x-lg q-gutter-y-xs q-mb-sm">
              <q-radio
                :model-value="publicHostsMode"
                val="automatic"
                dense
                label="Automatic"
                @update:model-value="setPublicHostsMode"
                ><q-tooltip max-width="26em">
                  <div>
                    WTF chooses three well-known hosts that answer
                    {{ host?.name ?? 'the machine WTF runs on' }} quickly.
                  </div>
                  <div v-if="chosenHostsText" class="q-mt-xs">
                    Now: {{ chosenHostsText }}
                  </div>
                  <div v-if="chosenHostsText" class="q-mt-xs">
                    Click "Only my own" to start from these.
                  </div>
                </q-tooltip></q-radio
              >
              <q-radio
                :model-value="publicHostsMode"
                val="both"
                dense
                label="Automatic, plus my own"
                @update:model-value="setPublicHostsMode"
              />
              <q-radio
                :model-value="publicHostsMode"
                val="own"
                dense
                label="Only my own"
                @update:model-value="setPublicHostsMode"
              />
            </div>
            <q-list
              v-if="publicHostsMode !== 'automatic'"
              bordered
              separator
              class="hostList q-mt-sm"
            >
              <q-item v-for="h in listedChosenHosts" :key="h" dense>
                <q-item-section class="text-grey-7">
                  <q-item-label class="mono">{{ h }}</q-item-label>
                </q-item-section>
                <q-item-section side>
                  {{ kPublicHostOperators[h] }} - automatic
                </q-item-section>
              </q-item>
              <q-item v-for="h in m.publicHosts" :key="h" dense>
                <q-item-section>
                  <q-item-label class="mono">{{ h }}</q-item-label>
                </q-item-section>
                <q-item-section side>
                  {{ kPublicHostOperators[h] }}
                </q-item-section>
                <q-item-section side>
                  <q-btn
                    flat
                    round
                    dense
                    size="sm"
                    icon="mdi-close"
                    :aria-label="`Remove ${h}`"
                    @click="removePublicHost(h)"
                    ><q-tooltip>{{ `Remove ${h}` }}</q-tooltip></q-btn
                  >
                </q-item-section>
              </q-item>
              <q-item v-if="m.publicHosts.length === 0" dense>
                <q-item-section class="text-grey-7">
                  {{
                    publicHostsMode === 'both'
                      ? 'None of your own yet: add one below.'
                      : 'None: the Internet probes have nothing to probe.'
                  }}
                </q-item-section>
              </q-item>
            </q-list>
            <div
              v-if="publicHostsMode !== 'automatic'"
              class="row items-start no-wrap q-mt-sm hostList"
            >
              <q-input
                v-model="newPublicHost"
                class="col"
                dense
                outlined
                hide-bottom-space
                placeholder="Add a host - an IPv4 address"
                :error="newPublicHostError !== undefined"
                :error-message="newPublicHostError"
                @keyup.enter="addPublicHost"
              />
              <q-btn
                class="q-ml-sm"
                unelevated
                color="primary"
                label="Add"
                :disable="!canAddPublicHost"
                @click="addPublicHost"
              />
            </div>
            <div class="note">
              <q-badge outline color="deep-orange-9" label="Planned" /> Host
              names, and on a network with IPv6 the default hosts' IPv6
              addresses too -
              <span class="mono">{{ kDefaultPublicHostsIPv6.join(', ') }}</span>
              - as IPv6 often takes another path.
            </div>
            <div class="note">
              Probed through the default route, so they measure the network that
              holds it.
            </div>
          </q-card-section>

          <q-card-section>
            <div class="subHeading">Schedule</div>
            <div class="sentence">
              <span class="sentenceLead">Probes:</span>
              <span>every</span>
              <q-select
                v-model="m.intervalMinutes"
                :options="kIntervalMinutesChoices_"
                dense
                outlined
                class="inlineNumberSelect"
              />
              <span>minutes, a burst of</span>
              <q-input
                :model-value="m.probesPerBurst"
                @update:model-value="
                  (v) => m && (m.probesPerBurst = toCount_(v, 1))
                "
                type="number"
                min="1"
                max="1000"
                dense
                outlined
                class="inlineNumber"
              />
              <span>probes,</span>
              <q-input
                :model-value="m.probeSpacingSeconds"
                @update:model-value="
                  (v) => m && (m.probeSpacingSeconds = toSeconds_(v, 0.1))
                "
                type="number"
                min="0.1"
                max="60"
                step="0.1"
                dense
                outlined
                class="inlineNumber"
              />
              <span>s apart; each times out after</span>
              <q-input
                :model-value="m.probeTimeoutSeconds"
                @update:model-value="
                  (v) => m && (m.probeTimeoutSeconds = toSeconds_(v, 0.1))
                "
                type="number"
                min="0.1"
                max="30"
                step="0.1"
                dense
                outlined
                class="inlineNumber"
              />
              <span>s.</span>
            </div>
            <div class="sentence" :class="{ faded: !m.wifi && !m.traffic }">
              <span class="sentenceLead">Wi-Fi and traffic:</span>
              <span>read every</span>
              <q-input
                :model-value="m.sampleSeconds"
                @update:model-value="
                  (v) => m && (m.sampleSeconds = toCount_(v, 1))
                "
                type="number"
                min="1"
                :max="m.intervalMinutes * 60"
                dense
                outlined
                class="inlineNumber"
              />
              <span
                >s, so a spike between bursts still shows; each interval's
                samples are summarized, as a burst is.</span
              >
            </div>
            <div class="summary">
              <div>
                <q-icon name="mdi-swap-vertical" class="q-mr-xs" />
                {{ probePacketsSummary }}
              </div>
              <div v-if="probeTargetCount > 0" class="summaryDetail">
                {{ probeTargetsSummary }}
              </div>
              <div>
                <q-icon name="mdi-timer-outline" class="q-mr-xs" />
                {{ burstSummary }}
              </div>
              <div v-if="burstOutlastsInterval" class="text-negative">
                <q-icon name="mdi-alert-outline" class="q-mr-xs" />
                A burst must be shorter than the time between bursts.
              </div>
            </div>
            <div class="note">
              A change takes effect from the next interval. Each interval length
              is stored in its own day documents, so changing it mid-day starts
              new ones.
            </div>
          </q-card-section>

          <q-card-section>
            <div class="subHeading">Watched devices</div>
            <div v-if="watchedDevices === undefined" class="emptyState">
              <q-spinner size="1.2em" />
            </div>
            <div v-else-if="watchedDevices.length === 0" class="emptyState">
              None. A device is watched from its own page (its Details tab);
              each watched device is probed with every burst.
            </div>
            <template v-else>
              <div class="para">
                <template v-for="(d, i) in watchedDevices" :key="d.id">
                  <span v-if="i > 0">, </span>
                  <a :href="`/#/device/${d.id}`">{{ d.name }}</a>
                </template>
              </div>
              <div class="note">
                Probed with every burst, at the addresses each has now. A device
                is watched from its own page (its Details tab).
              </div>
            </template>
          </q-card-section>

          <q-card-section>
            <div class="subHeading">Keeping data</div>
            <div class="para">
              Each interval, each series' probes or samples become one row:
              tried, answered, min, average, max, p95 - and for probes, jitter.
            </div>
            <div class="para">
              About {{ Math.round(measurementKBPerDay) }} KB a day on a typical
              host - all of it kept until aging (the Aging tab) is built.
            </div>
          </q-card-section>
        </q-card>

        <!--Aging-->
        <q-card v-if="shows_('aging')" class="pageCard settingsCard">
          <q-card-section class="q-pb-sm">
            <div class="row items-center">
              <div class="text-h6">Aging - how long data is kept</div>
              <q-badge
                class="q-ml-sm"
                outline
                color="deep-orange-9"
                label="Planned"
              />
            </div>
            <div class="keptIn">
              <q-icon :name="kKeptIn_.database.icon" /> Kept in:
              {{ kKeptIn_.database.text }}
            </div>
          </q-card-section>
          <q-separator />
          <q-card-section>
            <div class="para">
              Old data gets coarser, but is never mixed: a row stays one series,
              one device or one network, so a changed matching rule can be
              re-run over all of it. Until aging is built, everything is kept;
              these are its planned defaults.
            </div>
            <q-toggle v-model="aging.enabled" disable label="Age old data" />
          </q-card-section>

          <q-card-section class="faded">
            <div class="subHeading">Measurements</div>
            <div class="sentence">
              <span>Keep the 5-minute rows for</span>
              <q-input
                :model-value="aging.measurements.fiveMinuteRowsWeeks"
                disable
                type="number"
                dense
                outlined
                class="inlineNumber"
              />
              <span>weeks, then hourly rows</span>
              <q-select
                v-model="aging.measurements.hourlyRowsKept"
                :options="kHourlyRowsKeptChoices_"
                disable
                dense
                outlined
                class="inlineSelect"
              />
            </div>
            <div class="sentence">
              <span>Around a bad period - a loss of</span>
              <q-input
                :model-value="aging.badPeriods.lossPercent"
                disable
                type="number"
                dense
                outlined
                class="inlineNumber"
              />
              <span>% or more, or a round-trip time</span>
              <q-input
                :model-value="aging.badPeriods.timesUsualRoundTrip"
                disable
                type="number"
                dense
                outlined
                class="inlineNumber"
              />
              <span>times its usual - keep the 5-minute rows for</span>
              <q-input
                :model-value="aging.badPeriods.keptMonths"
                disable
                type="number"
                dense
                outlined
                class="inlineNumber"
              />
              <span>months: bad periods are what gets looked at later.</span>
            </div>
            <div class="summary">
              <q-icon name="mdi-database-outline" class="q-mr-xs" />
              {{ measurementsSizeSummary }}
            </div>

            <div class="subHeading q-mt-md">History - what was seen, when</div>
            <div class="sentence">
              <span>Keep the 5-minute snapshots for</span>
              <q-input
                :model-value="aging.history.fiveMinuteWeeks"
                disable
                type="number"
                dense
                outlined
                class="inlineNumber"
              />
              <span>weeks, then hourly ones; after</span>
              <q-input
                :model-value="aging.history.firstAndLastSeenAfterMonths"
                disable
                type="number"
                dense
                outlined
                class="inlineNumber"
              />
              <span>months, only when each thing was first and last seen.</span>
            </div>

            <div class="subHeading q-mt-md">Devices and networks</div>
            <div class="sentence">
              <span>Forget one not seen for</span>
              <q-input
                :model-value="aging.forgetUnseenAfterDays"
                disable
                type="number"
                dense
                outlined
                class="inlineNumber"
              />
              <span>days - unless you gave it a name, tags or notes.</span>
            </div>
          </q-card-section>
        </q-card>

        <!--Sharing-->
        <q-card v-if="shows_('sharing')" class="pageCard settingsCard">
          <q-card-section class="q-pb-sm">
            <div class="row items-center">
              <div class="text-h6">Sharing with other WTF agents</div>
              <q-badge
                class="q-ml-sm"
                outline
                color="deep-orange-9"
                label="Planned"
              />
            </div>
            <div class="keptIn">
              <q-icon :name="kKeptIn_.database.icon" /> Kept in:
              {{ kKeptIn_.database.text }}
            </div>
          </q-card-section>
          <q-separator />
          <q-card-section>
            <div class="para">
              WTF agents on several machines share what each one sees, so each
              shows the whole network - and two vantage points tell "the network
              is bad" from "one machine's Wi-Fi is bad". WTF agents tell each
              other every WTF agent they know, so one on another network becomes
              known through the others.
            </div>
            <q-list>
              <q-item tag="label" dense disable>
                <q-item-section>
                  <q-item-label>Find WTF agents on this LAN</q-item-label>
                  <q-item-label caption>
                    By SSDP - multicast, so on this LAN only.
                  </q-item-label>
                </q-item-section>
                <q-item-section side>
                  <q-toggle v-model="sharing.findOnLAN" disable />
                </q-item-section>
              </q-item>
            </q-list>
            <div class="subHeading">WTF agents added by address</div>
            <div class="emptyState">
              None. Add one that SSDP cannot reach - across a VPN, say.
            </div>
            <div class="row items-start no-wrap q-mt-sm hostList">
              <q-input
                model-value=""
                class="col"
                dense
                outlined
                disable
                placeholder="A host name or address, and its port"
              />
              <q-btn
                class="q-ml-sm"
                unelevated
                color="primary"
                label="Add"
                disable
              />
            </div>
          </q-card-section>
        </q-card>

        <!--This WTF agent-->
        <q-card
          v-if="instance && shows_('instance')"
          class="pageCard settingsCard"
        >
          <q-card-section class="q-pb-sm">
            <div class="text-h6">
              This WTF agent<HostText
                v-if="host"
                text=", on {host}"
                :host="host"
              />
            </div>
            <div class="keptIn">
              <q-icon :name="kKeptIn_.instance.icon" /> Kept in:
              {{ kKeptIn_.instance.text }}
            </div>
          </q-card-section>
          <q-separator />
          <q-card-section>
            <div class="para">
              To change one of these, edit
              <span class="mono">{{ instance.settingsFile }}</span
              >, then restart WTF.
            </div>
            <div class="settingGrid">
              <div class="settingLabel">HTTP</div>
              <div>
                <div class="readOnlyValue">
                  Port <span class="mono">{{ instance.webServerPort }}</span>
                </div>
                <div v-if="instance.webServerProblem" class="text-negative">
                  Not working since WTF started: {{ instance.webServerProblem }}
                </div>
                <div class="note">
                  The UI and the API are on this port and on HTTPS's. They must
                  agree with whatever is in front of WTF - a reverse proxy, a
                  container's port mapping - so they are changed in the file:
                  <span class="mono">"WebServerPort"</span>, and
                  <span class="mono">"HTTPS": { "Port": ... }</span>. On Linux,
                  a port below 1024 needs root.
                </div>
              </div>

              <div class="settingLabel">HTTPS</div>
              <div v-if="instance.https">
                <div class="readOnlyValue">
                  <div v-if="instance.https.port">
                    Port <span class="mono">{{ instance.https.port }}</span>
                  </div>
                  <div v-if="instance.https.certificate">
                    Certificate:
                    <template v-if="instance.https.certificate.madeByWTF"
                      >made by WTF<template
                        v-if="instance.https.certificate.file"
                        >, in
                        <span class="mono">{{
                          instance.https.certificate.file
                        }}</span></template
                      ></template
                    >
                    <span v-else class="mono">{{
                      instance.https.certificate.file
                    }}</span>
                    - expires
                    {{
                      new Date(
                        instance.https.certificate.expires
                      ).toLocaleDateString()
                    }}
                  </div>
                </div>
                <div v-if="instance.https.problem" class="text-negative">
                  Not working since WTF started: {{ instance.https.problem }}
                </div>
                <div class="note">
                  <template v-if="instance.https.certificate?.madeByWTF">
                    A browser warns about a certificate WTF made, as no
                    authority it trusts signed it; once you accept it, the
                    connection is encrypted.
                  </template>
                  To use your own certificate, save it as
                  <span class="mono">https-cert.pem</span>, and its private key
                  as <span class="mono">https-key.pem</span>, in
                  <span class="mono">{{ instance.dataDirectory }}</span
                  >, then restart WTF.
                </div>
              </div>
              <div v-else>
                <div class="readOnlyValue">Off</div>
                <div class="note">
                  To turn it on, remove
                  <span class="mono">"Enabled": false</span> from
                  <span class="mono">"HTTPS"</span> in the file.
                </div>
              </div>

              <div class="settingLabel">Database</div>
              <div>
                <div class="readOnlyValue">
                  {{ instance.database.kind }}:
                  <span class="mono">{{ instance.database.path }}</span>
                </div>
              </div>

              <div class="settingLabel">Backup</div>
              <div>
                <div class="readOnlyValue">
                  <template v-if="instance.backupFile">
                    A copy of the database, as JSON, in
                    <span class="mono">{{ instance.backupFile }}</span> - made
                    with each database update, every 30 s
                  </template>
                  <template v-else>Off</template>
                </div>
                <div class="note">
                  Off by default; to turn it on, give the file
                  <span class="mono"
                    >"BackupData": { "File": "backup.json" }</span
                  >. A daily copy is
                  <q-badge outline color="deep-orange-9" label="Planned" />.
                </div>
              </div>

              <div class="settingLabel">Logging</div>
              <div class="readOnlyValue">
                <div>
                  <q-icon
                    :name="
                      instance.logging.toSystemLog ? 'mdi-check' : 'mdi-close'
                    "
                  />
                  To the system log - syslog, or the Windows event log
                </div>
                <div>
                  <q-icon
                    :name="
                      instance.logging.toStdOut ? 'mdi-check' : 'mdi-close'
                    "
                  />
                  To standard output - useful with --run-directly
                </div>
              </div>
            </div>
          </q-card-section>
        </q-card>

        <!--Display-->
        <q-card v-if="shows_('display')" class="pageCard settingsCard">
          <q-card-section class="q-pb-sm">
            <div class="text-h6">Display</div>
            <div class="keptIn">
              <q-icon :name="kKeptIn_.browser.icon" /> Kept in:
              {{ kKeptIn_.browser.text }}
            </div>
          </q-card-section>
          <q-separator />
          <q-card-section>
            <div class="para">
              Each page opens as you last left it in this browser - so each
              browser keeps its own, for each WTF it opens. A page's Clear
              button clears its filters.
            </div>
            <q-list dense>
              <q-item v-for="v in kRememberedViews_" :key="v.page">
                <q-item-section>
                  <q-item-label>{{ v.page }}</q-item-label>
                  <q-item-label caption>{{ v.what }}</q-item-label>
                </q-item-section>
              </q-item>
            </q-list>
          </q-card-section>
        </q-card>
      </template>
    </div>

    <q-page-sticky v-if="dirty" position="bottom" :offset="[0, 18]">
      <q-banner rounded dense inline-actions class="saveBar shadow-4">
        Unsaved changes
        <template v-slot:action>
          <q-btn flat label="Discard" :disable="saving" @click="discard" />
          <q-btn
            unelevated
            color="primary"
            label="Save"
            :loading="saving"
            :disable="!canSave"
            @click="save"
          />
        </template>
      </q-banner>
    </q-page-sticky>
  </q-page>
</template>

<style lang="scss" scoped>
.settingsColumn {
  display: flex;
  flex-direction: column;
  align-items: center;
  // room for the save bar
  padding-bottom: 72px;
}

.pageTitle,
.errorBanner,
.settingsCard {
  width: 100%;
  max-width: 880px;
}

.pageTitle {
  margin-bottom: 0.4em;
}

.pageTabs {
  width: 100%;
  max-width: 880px;
}

.tabsSeparator {
  margin-bottom: 1.2em;
}

.errorBanner {
  background-color: $red-1;
  border: 1px solid $red-3;
  margin-bottom: 1.2em;
}

.settingsCard {
  margin-bottom: 1.2em;
}

.text-h6 {
  font-size: 1.15rem;
  line-height: 1.6rem;
}

.keptIn {
  color: $grey-7;
  font-size: 0.85rem;
  margin-top: 2px;
}

.subHeading {
  font-weight: 500;
  font-size: 1rem;
  margin-top: 0.6em;
  margin-bottom: 0.4em;
}

.listHeader {
  padding: 8px 16px 2px 16px;
}

.note {
  color: $grey-8;
  font-size: 0.85rem;
  margin-top: 0.5em;
}

.para {
  margin-bottom: 0.6em;
}

.mono {
  font-family: Consolas, Menlo, monospace;
  overflow-wrap: anywhere; // a file's path has no spaces to wrap at
}

.hostList {
  max-width: 560px;
}

.sentence {
  display: flex;
  flex-wrap: wrap;
  align-items: center;
  gap: 6px 8px;
  margin: 0.4em 0;
}

.sentenceLead {
  font-weight: 500;
}

.inlineNumber {
  width: 4.5em;
}

.inlineNumberSelect {
  width: 5.5em;
}

.inlineSelect {
  width: 9.5em;
}

.summary {
  background-color: $blue-grey-1;
  border-radius: 4px;
  padding: 8px 12px;
  margin-top: 0.8em;
  line-height: 1.7em;
}

.emptyState {
  border: 1px dashed $grey-5;
  border-radius: 4px;
  padding: 10px 14px;
  color: $grey-8;
}

.summaryDetail {
  padding-left: 1.4em;
  color: $grey-8;
}

// not Quasar's own 'dimmed', which lays a dark overlay on the element
.faded {
  opacity: 0.6;
}

.settingGrid {
  display: grid;
  grid-template-columns: 10em 1fr;
  gap: 18px 16px;
  align-items: start;
}

@media (max-width: 600px) {
  .settingGrid {
    grid-template-columns: 1fr;
    gap: 4px;
  }
}

.settingLabel {
  font-weight: 500;
}

.readOnlyValue {
  overflow-wrap: anywhere;
}

.saveBar {
  background-color: white;
  border: 1px solid $grey-4;
  min-width: 320px;
}
</style>
