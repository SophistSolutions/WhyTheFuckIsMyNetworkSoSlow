<script setup lang="ts">
/**
 *  The Settings page. The settings kept in the database - what to measure, and how often - are edited here, and saved
 *  with Save (GET and PUT /api/v1/settings); this instance's, from AppSettings.json, are shown read-only
 *  (GET /api/v1/settings/instance). Parts marked Planned are not built: their controls show the planned defaults, disabled.
 */
import { useQuasar } from 'quasar';
import { computed, onMounted, reactive, ref } from 'vue';

import { IInstanceSettings, ISettings } from 'src/models/ISettings';
import {
  fetchInstanceSettings,
  fetchSettings,
  putSettings,
} from 'src/proxy/API';
import { PluralizeNoun } from 'src/utils/Linguistics';

const $q = useQuasar();

// Where a setting is kept
type KeptIn_ = 'instance' | 'database' | 'browser';
const kKeptIn_: Record<KeptIn_, { icon: string; text: string }> = {
  instance: {
    icon: 'mdi-application-cog-outline',
    text: 'this WTF instance (AppSettings.json) - read-only here',
  },
  database: {
    icon: 'mdi-database-outline',
    text: 'the database (shared with other WTF instances, later)',
  },
  browser: { icon: 'mdi-web', text: 'this browser' },
};

interface IMeasurementKind_ {
  name: string;
  explanation: string;
  field?: 'gateways' | 'internet'; // none: planned
}
const kProbes_: IMeasurementKind_[] = [
  {
    name: 'Gateway',
    explanation: "Round-trip time and loss to each network's router.",
    field: 'gateways',
  },
  {
    name: 'ISP',
    explanation:
      "The first hop past the router - the ISP's line. Noisy: routers answer such probes last.",
  },
  {
    name: 'Internet',
    explanation:
      "The public hosts below - three operators, so one's bad day is not taken for the network's.",
    field: 'internet',
  },
  {
    name: 'LAN devices',
    explanation: 'Only the devices you mark to watch.',
  },
];
const kReadFromOS_: IMeasurementKind_[] = [
  {
    name: 'Wi-Fi',
    explanation:
      "Signal quality and link rates of this host's Wi-Fi. Windows only, for now.",
  },
  {
    name: 'Traffic',
    explanation:
      "This host's bytes in and out, errors and drops, and TCP retransmits. Windows and Linux, for now.",
  },
];

// as the backend's defaults (Model.h)
const kDefaultPublicHosts_ = ['1.1.1.1', '8.8.8.8', '9.9.9.9'];
const kPublicHostOperators_: Record<string, string> = {
  '1.1.1.1': 'Cloudflare',
  '8.8.8.8': 'Google',
  '9.9.9.9': 'Quad9',
};
const kDefaultPublicHostsIPv6_ = [
  '2606:4700:4700::1111',
  '2001:4860:4860::8888',
  '2620:fe::fe',
];

// the divisors of an hour, so intervals start on UTC boundaries
const kIntervalMinutesChoices_ = [1, 2, 3, 4, 5, 6, 10, 12, 15, 20, 30, 60];

// The settings as stored, and as being edited
const saved = ref<ISettings | undefined>();
const edited = ref<ISettings | undefined>();
const instance = ref<IInstanceSettings | undefined>();
const loadError = ref<string | undefined>();
const saving = ref(false);

function copy_<T>(v: T): T {
  return JSON.parse(JSON.stringify(v)) as T;
}

onMounted(async () => {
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

// Public hosts: IPv4 addresses, as Stroika's Ping is (v3.0d25)
const kIPv4_ =
  /^(25[0-5]|2[0-4]\d|1\d\d|[1-9]?\d)(\.(25[0-5]|2[0-4]\d|1\d\d|[1-9]?\d)){3}$/;
const newPublicHost = ref('');
const newPublicHostError = computed((): string | undefined => {
  const h = newPublicHost.value.trim();
  if (h === '') {
    return undefined;
  }
  if (!kIPv4_.test(h)) {
    return 'An IPv4 address, for now - like 1.1.1.1';
  }
  if (m.value?.publicHosts.includes(h)) {
    return 'Already in the list';
  }
  return undefined;
});
const canAddPublicHost = computed(
  () =>
    newPublicHost.value.trim() !== '' && newPublicHostError.value === undefined
);
function addPublicHost() {
  if (canAddPublicHost.value && m.value !== undefined) {
    m.value.publicHosts.push(newPublicHost.value.trim());
    newPublicHost.value = '';
  }
}
function removePublicHost(h: string) {
  if (m.value !== undefined) {
    m.value.publicHosts = m.value.publicHosts.filter((x) => x !== h);
  }
}
const publicHostsAreTheDefaults = computed(
  () =>
    m.value !== undefined &&
    m.value.publicHosts.length === kDefaultPublicHosts_.length &&
    m.value.publicHosts.every((h, i) => h === kDefaultPublicHosts_[i])
);
function restoreDefaultPublicHosts() {
  if (m.value !== undefined) {
    m.value.publicHosts = [...kDefaultPublicHosts_];
  }
}

// What the schedule costs, in words
const probeTargets = computed((): string[] => {
  const result: string[] = [];
  if (m.value?.gateways) {
    result.push('the gateway');
  }
  const nHosts = m.value?.internet ? m.value.publicHosts.length : 0;
  if (nHosts > 0) {
    result.push(`${nHosts} ${PluralizeNoun('public host', nHosts)}`);
  }
  return result;
});
const probeTargetCount = computed(
  () =>
    (m.value?.gateways ? 1 : 0) +
    (m.value?.internet ? m.value.publicHosts.length : 0)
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
const display = reactive({
  rememberDevicesView: true,
  rememberNetworksView: true,
});
</script>

<template>
  <q-page class="q-pa-md">
    <div class="settingsColumn">
      <div class="pageTitle text-h5">Settings</div>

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
        <q-card class="pageCard settingsCard">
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
                  <q-item-label caption>{{ k.explanation }}</q-item-label>
                </q-item-section>
                <q-item-section side>
                  <q-toggle v-if="k.field" v-model="m[k.field]" />
                  <q-toggle v-else :model-value="true" disable />
                </q-item-section>
              </q-item>
              <q-item-label header class="listHeader">
                Read from this host's operating system - no network traffic
              </q-item-label>
              <q-item
                v-for="k in kReadFromOS_"
                :key="k.name"
                tag="label"
                dense
                disable
              >
                <q-item-section>
                  <q-item-label>
                    {{ k.name }}
                    <q-badge outline color="deep-orange-9" label="Planned" />
                  </q-item-label>
                  <q-item-label caption>{{ k.explanation }}</q-item-label>
                </q-item-section>
                <q-item-section side>
                  <q-toggle :model-value="true" disable />
                </q-item-section>
              </q-item>
            </q-list>
            <div class="note">
              <q-icon name="mdi-information-outline" /> Probes need raw ICMP
              sockets: on Linux and macOS, WTF running as root (as the installed
              service does); Windows lets any process probe. Without them probes
              are off, with a warning.
            </div>
          </q-card-section>

          <q-card-section :class="{ faded: !m.internet }">
            <div class="subHeading">Public hosts</div>
            <q-list bordered separator class="hostList">
              <q-item v-for="h in m.publicHosts" :key="h" dense>
                <q-item-section>
                  <q-item-label class="mono">{{ h }}</q-item-label>
                </q-item-section>
                <q-item-section side>
                  {{ kPublicHostOperators_[h] }}
                </q-item-section>
                <q-item-section side>
                  <q-btn
                    flat
                    round
                    dense
                    size="sm"
                    icon="mdi-close"
                    :aria-label="`Remove ${h}`"
                    :title="`Remove ${h}`"
                    @click="removePublicHost(h)"
                  />
                </q-item-section>
              </q-item>
              <q-item v-if="m.publicHosts.length === 0" dense>
                <q-item-section class="text-grey-7">
                  None: the Internet probes have nothing to probe.
                </q-item-section>
              </q-item>
            </q-list>
            <div class="row items-start no-wrap q-mt-sm hostList">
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
              <q-btn
                v-if="!publicHostsAreTheDefaults"
                class="q-ml-sm"
                flat
                color="primary"
                label="Restore the defaults"
                @click="restoreDefaultPublicHosts"
              />
            </div>
            <div class="note">
              <q-badge outline color="deep-orange-9" label="Planned" /> Host
              names, and on a network with IPv6 the default hosts' IPv6
              addresses too -
              <span class="mono">{{
                kDefaultPublicHostsIPv6_.join(', ')
              }}</span>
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
            <div class="sentence faded">
              <span class="sentenceLead">Wi-Fi and traffic:</span>
              <span>read every</span>
              <q-input
                :model-value="10"
                type="number"
                disable
                dense
                outlined
                class="inlineNumber"
              />
              <span>s, so a spike between bursts still shows.</span>
              <q-badge outline color="deep-orange-9" label="Planned" />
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

          <q-card-section class="faded">
            <div class="subHeading">
              Watched devices
              <q-badge outline color="deep-orange-9" label="Planned" />
            </div>
            <div class="emptyState">
              None. A device is watched from its own page; each watched device
              is probed with every burst.
            </div>
          </q-card-section>

          <q-card-section>
            <div class="subHeading">Keeping data</div>
            <div class="para">
              Each interval, each series' probes become one row: tried,
              answered, min, average, max, p95 and jitter.
            </div>
            <div class="para">
              About {{ Math.round(measurementKBPerDay) }} KB a day on a typical
              host - all of it kept until aging (below) is built.
            </div>
          </q-card-section>
        </q-card>

        <!--Aging-->
        <q-card class="pageCard settingsCard">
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
        <q-card class="pageCard settingsCard">
          <q-card-section class="q-pb-sm">
            <div class="row items-center">
              <div class="text-h6">Sharing with other WTF instances</div>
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
              WTF instances on several machines share what each one sees, so
              each shows the whole network - and two vantage points tell "the
              network is bad" from "this host's Wi-Fi is bad". Peers tell each
              other every peer they know, so one on another network becomes
              known through the others.
            </div>
            <q-list>
              <q-item tag="label" dense disable>
                <q-item-section>
                  <q-item-label>Find WTF instances on this LAN</q-item-label>
                  <q-item-label caption>
                    By SSDP - multicast, so on this LAN only.
                  </q-item-label>
                </q-item-section>
                <q-item-section side>
                  <q-toggle v-model="sharing.findOnLAN" disable />
                </q-item-section>
              </q-item>
            </q-list>
            <div class="subHeading">Peers added by address</div>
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

        <!--This instance-->
        <q-card v-if="instance" class="pageCard settingsCard">
          <q-card-section class="q-pb-sm">
            <div class="text-h6">This instance</div>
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
              <div class="settingLabel">Web server port</div>
              <div>
                <div class="readOnlyValue mono">
                  {{ instance.webServerPort }}
                </div>
                <div class="note">
                  The UI and the API share it. It must agree with whatever is in
                  front of WTF - a reverse proxy, a container's port mapping -
                  so it is changed in the file. On Linux, a port below 1024
                  needs root.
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
        <q-card class="pageCard settingsCard">
          <q-card-section class="q-pb-sm">
            <div class="row items-center">
              <div class="text-h6">Display</div>
              <q-badge
                class="q-ml-sm"
                outline
                color="deep-orange-9"
                label="Planned"
              />
            </div>
            <div class="keptIn">
              <q-icon :name="kKeptIn_.browser.icon" /> Kept in:
              {{ kKeptIn_.browser.text }}
            </div>
          </q-card-section>
          <q-separator />
          <q-card-section>
            <div class="para">
              The Devices and Networks pages remember how you last viewed them -
              filters, sort, columns - in this browser, so each browser keeps
              its own.
            </div>
            <q-list>
              <q-item tag="label" dense disable>
                <q-item-section>
                  <q-item-label>Devices page</q-item-label>
                  <q-item-label caption>
                    Remember its filters, sort and columns
                  </q-item-label>
                </q-item-section>
                <q-item-section side>
                  <q-toggle v-model="display.rememberDevicesView" disable />
                </q-item-section>
              </q-item>
              <q-item tag="label" dense disable>
                <q-item-section>
                  <q-item-label>Networks page</q-item-label>
                  <q-item-label caption>
                    Remember its filters, sort and columns
                  </q-item-label>
                </q-item-section>
                <q-item-section side>
                  <q-toggle v-model="display.rememberNetworksView" disable />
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
