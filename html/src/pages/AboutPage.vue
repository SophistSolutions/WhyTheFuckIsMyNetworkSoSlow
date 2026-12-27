<script setup lang="ts">
import { onMounted, onUnmounted, computed, ref } from "vue";
import { storeToRefs } from "pinia";
import { useQuasar } from "quasar";
import prettyBytes from "pretty-bytes";
import { Duration, DateTime } from "luxon";

import { kCompileTimeConfiguration } from "../config/config";
import {
  IAbout,
  IAPIEndpoint,
  IComponent,
  IDatabase,
  IWebServerStats,
} from "src/models/IAbout";
import { useNetStateStore } from "../stores/Net-State-store";
import { PluralizeNoun } from "src/utils/Linguistics";
import { gRuntimeConfiguration } from 'boot/configuration';

let polling: undefined | NodeJS.Timeout;
const $q = useQuasar();

const kUIComponents: IComponent[] = [
  {
    name: "Vue ",
    version: kCompileTimeConfiguration.VUE_VERSION,
    URL: "https://vuejs.org/",
  },
  { name: "Quasar ", version: $q.version, URL: "https://quasar.dev/" },
];

const kRefreshFrequencyInSeconds_: number = 10;

// Quasar sets it as it builds: true under quasar dev (npm run dev) and quasar build --debug
const kUIDebugBuild_ = Boolean(process.env.DEBUGGING);

const store = useNetStateStore();

const { about } = storeToRefs(store);
const { lastSuccessfulAPICall } = storeToRefs(store);

// Data / functions to show 'last successful communications'
const pageLoadedAt = new Date();
const now = ref(new Date()); // reactive now
function timeDiffInSeconds_(start: Date, end: Date) {
  return DateTime.fromJSDate(start).diff(DateTime.fromJSDate(end), "seconds").seconds;
}
const lastSuccessfulAPICallMessageStyle = computed(() => {
  // show in red if we've gotten some data, but not recently
  if (lastSuccessfulAPICall.value) {
    return timeDiffInSeconds_(now.value, lastSuccessfulAPICall.value) < 30
      ? ""
      : "color: red";
  } else {
    // show in red if we've never gotten data, and the page loaded a while ago
    return timeDiffInSeconds_(now.value, pageLoadedAt) < 5 ? "" : "color: red";
  }
});
function mySince_(agoDate: Date, nowDate: Date) {
  if (Math.abs(timeDiffInSeconds_(nowDate, agoDate)) < kRefreshFrequencyInSeconds_) {
    return "now";
  }
  return DateTime.fromJSDate(agoDate).toRelative({
    base: DateTime.fromJSDate(nowDate),
    round: true,
  });
}
const lastSuccessfulAPICallMessage = computed(() => {
  return lastSuccessfulAPICall.value
    ? mySince_(lastSuccessfulAPICall.value, now.value)
    : "no data received yet";
});

onMounted(() => {
  // first time check quickly, then more gradually
  store.fetchAboutInfo();
  if (polling) {
    clearInterval(polling);
  }
  polling = setInterval(() => {
    store.fetchAboutInfo();
    now.value = new Date(); // keep updating reactive now date, so lastSuccessfulAPICallMessage changes
  }, kRefreshFrequencyInSeconds_ * 1000);
});
onUnmounted(() => {
  clearInterval(polling);
});

// How long something has been running, in its two largest units: "5 days, 10 hours", "47 seconds"
function uptimeText_(time?: string): string {
  if (time == undefined) {
    return "?";
  }
  const d = Duration.fromISO(time).shiftTo("days", "hours", "minutes", "seconds");
  if (d.days >= 1) {
    return Duration.fromObject({ days: d.days, hours: d.hours }).toHuman({ showZeros: false });
  }
  if (d.hours >= 1) {
    return Duration.fromObject({ hours: d.hours, minutes: d.minutes }).toHuman({ showZeros: false });
  }
  if (d.minutes >= 1) {
    return Duration.fromObject({ minutes: d.minutes, seconds: Math.floor(d.seconds) }).toHuman({ showZeros: false });
  }
  return Duration.fromObject({ seconds: Math.floor(d.seconds) }).toHuman();
}

function prettyPrintMSDuration(time?: string) {
  if (time == undefined) {
    return "?";
  }
  // Sadly, this works poorly for sub-millisecond timing (as we often get). luxon fromISO just drops anything beyond ms accuracy
  // on the floor. Primitive special case handling of parse logic seems to be enuf for now...
  const d = Duration.fromISO(time);
  if (d.toMillis() == 0) {
    if (time.startsWith("PT") && time.endsWith("S")) {
      const ts = Number.parseFloat(time.substring(2, time.length - 3));
      if (ts < 0.001 && ts > 0.000001) {
        return (ts * 1000 * 1000).toFixed(1) + "μs";
      }
    }
    return "0s";
  }
  return d.toHuman({ unitDisplay: "narrow", showZeros: false });
}
function wsAPIMsg_(info: IAPIEndpoint, showShort: boolean): string {
  let msg = "";
  msg += `${info.callsCompleted} calls completed; `;
  msg += "\n";
  if (showShort) {
    msg += `${info.medianRunningAPITasks} running; `;
  }
  else {
    msg += `${info.medianRunningAPITasks} running tasks; `;
    msg += "\n";
  }
  msg += `${info.errors} ${PluralizeNoun("error", info.errors)}; `;
  msg += "\n";
  if (!showShort) {
    msg += "call ";
  }
  msg += `times: ${prettyPrintMSDuration(
    info.callTimes.median
  )}, max ${prettyPrintMSDuration(info.callTimes.max)}`;
  return msg;
}
function dbStatsMsg_(info: IDatabase, showShort: boolean): string {
  let msg = "";
  if (!showShort || info.errors != 0) {
    msg += `${info.errors} ${PluralizeNoun("error", info.errors)}; `;
  }
  if (info.fileSize) {
    if (!showShort) {
      msg += "\n";
    }
    msg += `${prettyBytes(info.fileSize)}; `;
  }
  if (!showShort) {
    msg += `\nN calls: ${info.reads} reads, ${info.writes} writes; `;
  }
  if (showShort) {
    msg += `reads: ${prettyPrintMSDuration(info.readDurationStats?.median)}, writes: ${prettyPrintMSDuration(info.writeDurationStats?.median)}`;
  } else {
    msg += `\nread duration: ${prettyPrintMSDuration(info.readDurationStats?.median)} median, ${prettyPrintMSDuration(info.readDurationStats?.max)} max;`;
    msg += `\nwrite duration: ${prettyPrintMSDuration(info.writeDurationStats?.median)} median, ${prettyPrintMSDuration(info.writeDurationStats?.max)} max`;
  }
  return msg;
}
function webServerMsg_(info: IWebServerStats, showShort: boolean): string {
  let msg = "";
  msg += `threadPool: {size: ${info.threadPool.threads}, queued: ${info.threadPool.tasksStillQueued
    }, aveRunTime: ${prettyPrintMSDuration(info.threadPool.averageTaskRunTime)}}`;
  msg += `\nconnections: {${info.connections.open} open, ${info.connections.active} active`;
  if (!showShort) {
    msg += `, \n openLifetime: ${prettyPrintMSDuration(
      info.connections.openConnectionsLifetime.median
    )}, openRequestsLifetime: ${prettyPrintMSDuration(
      info.connections.openConnectionsRequests.median
    )}, activeRequestsLifetime: ${prettyPrintMSDuration(
      info.connections.activeConnectionsRequests.median
    )}`;
  }
  msg += "}";
  if (info.connections.piningForTheFjords != 0) {
    msg += `piningForTheFjords: ${info.connections.piningForTheFjords},`;
  }
  return msg;
}
</script>

<template>
  <q-page class="q-pa-md">
    <div class="row text-h5">
      <div class="col">About 'Why The Fuck is My Network So Slow'</div>
    </div>

    <div class="row q-pa-md justify-center">
      <!--App Description Overview-->
      <q-card class="pageCard col-11">
        <q-card-section class="text-h6">
          <span>Vision</span>
        </q-card-section>
        <q-card-section style="margin-left: 2em">
          Why The Fuck is My Network So Slow monitors your local network, and tracks over
          time what devices are on the network, and what traffic those devices generate.
          It also monitors the 'speed' of your various network links. It allows you to see
          what is normal behavior on your network, and notify you of interesting
          aberrations, to help see why your network maybe sometimes slow.
        </q-card-section>
        <q-card-section style="margin-left: 2em">
          Each running copy of WTF is a WTF agent: it sees the network from the machine it
          runs on. Multiple WTF agents can be set up on different machines on a network to
          share information with each other, to help get a better multi-dimensional (and
          sometimes more consistent) view of your network.
        </q-card-section>
      </q-card>

      <!--App Stats-->
      <q-card class="pageCard col-11">
        <q-card-section>
          <div class="row">
            <div class="col-3 text-h6">WTF App</div>
            <div class="col-9">
              <div class="row" v-if="about">
                <div class="col-3">Version</div>
                <div class="col">{{ about.applicationVersion }}</div>
              </div>
              <div class="row" v-if="about?.serverInfo.debugBuild">
                <div class="col-3"><q-icon name="mdi-alert-outline" color="warning" size="xs" class="q-mr-xs" />Debug build</div>
                <div class="col">WTF's service is a Debug build: much slower than a Release build, so its speed is no guide
                  to WTF's</div>
              </div>
              <div class="row" v-if="kUIDebugBuild_">
                <div class="col-3"><q-icon name="mdi-alert-outline" color="warning" size="xs" class="q-mr-xs" />Debug build</div>
                <div class="col">This web UI is a debug build (quasar dev, or quasar build --debug): slower than a production
                  build</div>
              </div>
              <div class="row">
                <div class="col-3"><q-tooltip>last successful message received</q-tooltip>Web Services URL</div>
                <div class="col">{{ gRuntimeConfiguration.API_ROOT }}</div>
              </div>
              <div class="row">
                <div class="col-4"><q-tooltip>last successful message received</q-tooltip>Last message</div>
                <div class="col" :style="lastSuccessfulAPICallMessageStyle">{{
                  lastSuccessfulAPICallMessage
                }}</div>
              </div>
              <div class="row">
                <div class="col-4"><q-tooltip>Web Service</q-tooltip>API Docs:</div>
                <a :href="gRuntimeConfiguration.API_ROOT + '/api'" target="_new">{{ gRuntimeConfiguration.API_ROOT
                }}/api</a>
              </div>
              <div class="row" v-if="about">
                <div class="col-3">Components</div>
                <div class="col">
                  <div class="row" v-for="c in about.serverInfo.componentVersions.concat(kUIComponents)" :key="c.name">
                    <div class="col-2">
                      <a :href="c.URL" target="_new">{{ c.name }}</a>
                    </div>
                    <div class="col">{{ c.version }}</div>
                  </div>
                </div>
              </div>
              <div class="row" v-if="about">
                <div class="col-3">
                  <q-tooltip>Average CPU usage of the WTF (server app process) over the last 30 seconds;<br />
                    Units 1=1 logical core</q-tooltip>
                  CPU-Usage
                </div>
                <div class="col">
                  {{
                    about.serverInfo.currentProcess.averageCPUTimeUsed?.toFixed(2) || "?"
                  }}
                  CPUs
                </div>
              </div>
              <div class="row" v-if="about"><q-tooltip>Combined I/O rate (network+disk)</q-tooltip>
                <div class="col-3 truncateWithElipsis">IO Rate (read; write)</div>
                <div class="col" v-if="
                  about.serverInfo.currentProcess.combinedIOReadRate != undefined &&
                  about.serverInfo.currentProcess.combinedIOWriteRate != undefined
                ">
                  {{
                    prettyBytes(about.serverInfo.currentProcess.combinedIOReadRate)
                  }}/sec ;
                  {{
                    prettyBytes(about.serverInfo.currentProcess.combinedIOWriteRate)
                  }}/sec
                </div>
              </div>
              <div class="row" v-if="about">
                <div class="col-3"><q-tooltip>How long has the service been running</q-tooltip>
                  Uptime
                </div>
                <div class="col" v-if="about.serverInfo.currentProcess.processUptime">
                  {{ uptimeText_(about.serverInfo.currentProcess.processUptime) }}
                </div>
              </div>
              <div class="row" v-if="about">
                <div class="col-3">
                  <q-tooltip>Working set size, or RSS resident set size (how much RAM is an active use)</q-tooltip>
                  Memory
                </div>
                <div class="col" v-if="about.serverInfo.currentProcess.workingOrResidentSetSize">
                  {{
                    prettyBytes(about.serverInfo.currentProcess.workingOrResidentSetSize)
                  }}
                </div>
              </div>
              <div class="row" v-if="about">
                <div class="col-3">
                  <q-tooltip>Information about app WebService endpoint (median #connections, timing, Q-lengths) over the last 5 minutes; hover for more details</q-tooltip>
                  WSAPI
                </div>
                <div class="col" v-if="about.serverInfo.apiEndpoint">
                  <q-tooltip>{{ wsAPIMsg_(about.serverInfo.apiEndpoint, false) }}</q-tooltip>
                  {{ wsAPIMsg_(about.serverInfo.apiEndpoint, true) }}
                </div>
              </div>
              <div class="row" v-if="about">
                <div class="col-3">
                  <q-tooltip>Information about database: size on disk, median read/write times over the last 5 minutes; hover for more details</q-tooltip>
                  DB
                </div>
                <div class="col" v-if="about.serverInfo.database">
                  <q-tooltip>{{ dbStatsMsg_(about.serverInfo.database, false) }}</q-tooltip>
                  {{ dbStatsMsg_(about.serverInfo.database, true) }}
                </div>
              </div>
              <div class="row" v-if="about">
                <div class="col-3">
                  <q-tooltip>Information about app WebServer Stats (median #connections, timing, Q-lengths) over the last 5 minutes; hover for more details</q-tooltip>
                  WebServer
                </div>
                <div class="col" v-if="about.serverInfo.webServer">
                  <q-tooltip>{{ webServerMsg_(about.serverInfo.webServer, false) }}</q-tooltip>
                  {{ webServerMsg_(about.serverInfo.webServer, true) }}
                </div>
              </div>
            </div>
          </div>
        </q-card-section>
      </q-card>

      <!--App Running on-->
      <q-card class="pageCard col-11" v-if="about">
        <q-card-section>
          <div>
            <div class="row" v-if="about">
              <div class="col-3 text-h6">WTF Running on</div>
              <div class="col-9">
                <div class="row">
                  <div class="col-3">OS</div>
                  <div class="col">
                    {{
                      about.serverInfo.currentMachine.operatingSystem.fullVersionedName
                    }}
                  </div>
                </div>
                <div class="row"><q-tooltip>How long has the machine (hosting the service) been running</q-tooltip>
                  <div class="col-3">Uptime</div>
                  <div class="col">
                    {{ uptimeText_(about.serverInfo.currentMachine.machineUptime) }}
                  </div>
                </div>
                <div class="row">
                  <q-tooltip>How many threads in each (logical) processors Run-Q on average. 0 means no use, 1 means ALL cores fully used with no Q, and 2 means all cores fully utilized and each core with a Q length of 1</q-tooltip>
                  <div class="col-3">Run-Q</div>
                  <div class="col" v-if="about.serverInfo.currentMachine.runQLength != null">
                    {{ about.serverInfo.currentMachine.runQLength?.toFixed(2) || "?" }}
                    threads
                  </div>
                </div>
                <div class="row">
                  <q-tooltip>Average CPU usage for the last 30 seconds for the entire machine hosting the service.<br />
                    Units 1=1 logical core</q-tooltip>
                  <div class="col-3">CPU-Usage</div>
                  <div class="col" v-if="about.serverInfo.currentMachine.totalCPUUsage != null">
                    {{ about.serverInfo.currentMachine.totalCPUUsage?.toFixed(2) || "?" }}
                    CPUs
                  </div>
                </div>
              </div>
            </div>
          </div>
        </q-card-section>
      </q-card>

      <!--Written by-->
      <q-card class="pageCard col-11">
        <q-card-section>
          <div class="row">
            <div class="col-3 text-h6">Written by</div>
            <div class="col-9">
              <div class="row">
                <div class="col-4">Lewis G. Pringle, Jr.</div>
                <div class="col">
                  <a href="https://www.linkedin.com/in/lewispringle/" target="_new">LinkedIn</a>
                  |
                  <a href="https://github.com/LewisPringle" target="_new">GitHub</a>
                </div>
              </div>
              <div class="row">
                <div class="col-4">Robert Lemos Pringle</div>
                <div class="col">
                  <a href="https://github.com/robertpringle" target="_new">GitHub</a>
                </div>
              </div>
            </div>
          </div>
        </q-card-section>
      </q-card>

      <!--Report issues at-->
      <q-card class="pageCard q-mt-md col-11">
        <q-card-section>
          <div class="row">
            <div class="col-3 text-h6">Report issues at</div>
            <div class="col-9">
              <a href="https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues" target="_new">github
                issues</a>
            </div>
          </div>
        </q-card-section>
      </q-card>
    </div>
  </q-page>
</template>

<style lang="scss" scoped>
.text-h6 {
  font-size: 11pt;
  line-height: 15pt;
}

.pageCard {
  margin-bottom: 1.2em;
  max-width: 750px;
}

.q-card__section {
  padding-top: 8px;
  padding-bottom: 8px;
}
</style>
