import { defineStore } from 'pinia';
import { Ref } from 'vue';

import { INetwork } from '../models/network/INetwork';
import { INetworkInterface } from '../models/network/INetworkInterface';

import { IDevice } from '../models/device/IDevice';
import { ISortBy } from '../models/device/SearchSpecification';
import { IAbout } from '../models/IAbout';
import { Equals } from '../utils/Objects';
import {
  fetchAboutInfo,
  fetchAllDevices,
  fetchDevice,
  fetchDevices,
  fetchNetwork,
  fetchNetworks,
  fetchNetworkInterface,
} from '../proxy/API';

import { kCompileTimeConfiguration } from '../config/config';

// @todo perhaps add in 'lasttimerequested' and 'lastTimeSuccessfulResponse' and throttle/dont request
// (not sure where in model) if outtsanding requests etc) and maybe show in UI if data stale
interface ILoading {
  numberOfTimesLoaded: number;
  numberOfOutstandingLoadRequests: number;
}

// The device fetches fetchDevicesQueued has queued. Not store state: nothing displays it, and it holds every device ID.
// Fetching thousands at once fails most of them in the browser (Chrome: ERR_INSUFFICIENT_RESOURCES). Over HTTP/1.1 a
// browser opens at most 6 connections to a host; 8 keeps a spare request or two waiting in the browser, so a connection
// whose response just arrived starts its next at once, not after this code has handled that response. Over HTTP/2 (one
// connection, many streams) a higher limit would do better.
const kMaxQueuedDeviceFetchesInFlight_ = 8;
const queuedDeviceFetches_ = new Set<string>();
let numberOfDeviceFetchWorkers_ = 0;

// What the queued fetches found changed, stored together every kQueuedDeviceUpdatesInterval_ ms: each store of a
// device recomputes and re-renders what lists devices, at a cost that grows with the number of devices.
const kQueuedDeviceUpdatesInterval_ = 500;
const pendingDeviceUpdates_ = new Map<string, IDevice>();
let pendingDeviceUpdatesTimer_: ReturnType<typeof setTimeout> | undefined;

function takeFirst_(s: Set<string>): string | undefined {
  for (const i of s) {
    s.delete(i);
    return i;
  }
  return undefined;
}

/// DRAFT new WTF app data store  - maybe should be called cached-network-state-store?

export const useNetStateStore = defineStore('Net-State-Store', {
  state: () => ({
    about: undefined as IAbout | undefined,
    lastSuccessfulAPICall: undefined as Ref<Date | undefined>,
    rolledUpAvailableNetworkIDs: new Set() as Set<string>,
    // cache of objects, some of which maybe primary networks (rollups) and some maybe details
    networkDetails: {} as { [key: string]: INetwork },
    loadingActiveNetworks: {
      numberOfTimesLoaded: 0,
      numberOfOutstandingLoadRequests: 0,
    } as ILoading,
    loadingNetworkDetailsForID: new Set() as Set<string>,
    networkInterfaces: {} as { [key: string]: INetworkInterface },
    loadingNetworkInterfaceDetailsForID: new Set() as Set<string>,
    rolledUpDeviceIDs: new Set() as Set<string>,
    // cache of objects, some of which maybe primary devices (rollups) and some maybe details
    deviceDetails: {} as { [key: string]: IDevice },
    loadingActiveDevices: {
      numberOfTimesLoaded: 0,
      numberOfOutstandingLoadRequests: 0,
    } as ILoading,
    loadingDeviceDetailsForID: new Set() as Set<string>,
  }),
  getters: {
    getLoading_Networks: (state) => {
      return state.loadingActiveNetworks;
    },
    getLoading_Devices: (state) => {
      return state.loadingActiveDevices;
    },
    getAvailableNetworks: (state) => {
      return [...state.rolledUpAvailableNetworkIDs].flatMap((ni) =>
        state.networkDetails[ni] ? [state.networkDetails[ni]] : []
      );
    },
    getNetwork: (state) => {
      return (id: string) => state.networkDetails[id];
    },
    getNetworkInterface: (state) => {
      return (id: string): INetworkInterface | undefined =>
        state.networkInterfaces[id];
    },
    getNetworkInterfaces: (state) => {
      // untested as of 2022-11-24 - not sure the reduce part is right
      return (ids: string[]) =>
        Object.keys(state.networkInterfaces)
          .filter((key) => ids.includes(key))
          .reduce((obj: { [key: string]: INetworkInterface }, key) => {
            obj[key] = state.networkInterfaces[key];
            return obj;
          }, {});
    },
    // whether a network lies wholly inside one computer (a docker bridge, a VM's host-only network): every interface it
    // is seen through is host-internal. False till their details are here (fetchMissingInterfacesOf).
    isHostInternalNetwork: (state) => {
      return (id: string): boolean => {
        const interfaces = state.networkDetails[id]?.attachedInterfaces ?? [];
        return (
          interfaces.length > 0 &&
          interfaces.every(
            (i) => state.networkInterfaces[i]?.hostInternal === true
          )
        );
      };
    },
    getDevices: (state) => {
      return [...state.rolledUpDeviceIDs].flatMap((di) =>
        state.deviceDetails[di] ? [state.deviceDetails[di]] : []
      );
    },
    getDevice: (state) => {
      return (id: string) => state.deviceDetails[id];
    },
  },
  actions: {
    async fetchAvailableNetworks() {
      if (this.loadingActiveNetworks.numberOfOutstandingLoadRequests > 2) {
        console.log('Suppressing fetchAvailableNetworks due to WSAPI delays');
        return;
      }
      this.loadingActiveNetworks.numberOfOutstandingLoadRequests++;
      let networkIDs = [];
      try {
        networkIDs = await fetchNetworks();
        // for now, fetch network before adding to rolledUpAvailableNetworkIDs, but really should
        // do other way and make calling code more OK with when details still null
        // if you reorder with teh code as is (--LGP 2022-12-13) - get sporadic failures running hitting nulls
        // as stuff loads
        this.rolledUpAvailableNetworkIDs.clear(); //UNSURE but i think best
        networkIDs.forEach(async (i: string) =>
          this.rolledUpAvailableNetworkIDs.add(i)
        );
        this.loadingActiveNetworks.numberOfTimesLoaded++;
        this.lastSuccessfulAPICall = new Date();
      } finally {
        this.loadingActiveNetworks.numberOfOutstandingLoadRequests--;
      }
      //  %todo reconsider - no need to fetch these just cuz we fetched network ids - many need if NEW ones (maybe track those) - but otherwise let soemting
      // exlse express interest in that id, and fetch it --LGP 2023-03-02
      networkIDs.forEach(async (i: string) => await this.fetchNetwork(i));
    },
    async fetchNetworkInterfaces(ids: string[]) {
      ids.forEach(async (i: string) => {
        if (this.loadingNetworkInterfaceDetailsForID.has(i)) {
          console.log(
            `Suppressing fetchNetworkInterface ${i} since in progress (throttling)`
          );
        } else {
          this.loadingNetworkInterfaceDetailsForID.add(i);
          try {
            this.networkInterfaces[i] = await fetchNetworkInterface(i);
          } finally {
            this.loadingNetworkInterfaceDetailsForID.delete(i);
          }
        }
      });
    },
    // the interfaces networks are seen through, those not here yet: isHostInternalNetwork needs them
    async fetchMissingInterfacesOf(networks: INetwork[]) {
      const missing = new Set(
        networks
          .flatMap((n) => n.attachedInterfaces ?? [])
          .filter((i) => this.networkInterfaces[i] === undefined)
      );
      if (missing.size > 0) {
        await this.fetchNetworkInterfaces([...missing]);
      }
    },
    async fetchNetworks(ids: string[]) {
      ids.forEach(async (id) => await this.fetchNetwork(id));
    },
    async fetchNetwork(i: string) {
      if (this.loadingNetworkDetailsForID.has(i)) {
        console.log(
          `Suppressing fetchNetwork ${i} since in progress (throttling)`
        );
      } else {
        this.loadingNetworkDetailsForID.add(i);
        try {
          // Suprising and disapointing that Equals optimization helps so much
          // I would have expected Pinia to do this check
          const r = await fetchNetwork(i);
          if (!Equals(r, this.networkDetails[i])) {
            if (kCompileTimeConfiguration.DEBUG_MODE) {
              console.log('new network value: id=', r.id);
            }
            this.networkDetails[i] = r;
            this.lastSuccessfulAPICall = new Date();
          }
        } finally {
          this.loadingNetworkDetailsForID.delete(i);
        }
      }
    },
    async fetchAboutInfo() {
      this.about = await fetchAboutInfo();
      this.lastSuccessfulAPICall = new Date();
    },
    async fetchActiveDevices(searchSpecs?: ISortBy) {
      // primitive WSAPI throttling
      if (this.loadingActiveDevices.numberOfOutstandingLoadRequests > 2) {
        console.log('Suppressing fetchActiveDevices due to WSAPI delays');
        return;
      }
      this.loadingActiveDevices.numberOfOutstandingLoadRequests++;
      let devices: string[] = [];
      try {
        devices = await fetchDevices(searchSpecs);
        this.rolledUpDeviceIDs.clear(); // unclear but probably sensible - careful of reactivity
        devices.forEach(async (i: string) => this.rolledUpDeviceIDs.add(i));
        this.loadingActiveDevices.numberOfTimesLoaded++;
        this.lastSuccessfulAPICall = new Date();
      } finally {
        this.loadingActiveDevices.numberOfOutstandingLoadRequests--;
      }
      //  %todo reconsider - no need to fetch these just cuz we fetched devices ids - many need if NEW ones (maybe track those) - but otherwise let soemting
      // exlse express interest in that id, and fetch it --LGP 2023-03-02
      this.fetchDevicesQueued(devices); // after reset numberOutstanding...
    },
    // Like fetchActiveDevices, but one request brings every device's details with it: for a page that can say nothing
    // until it has them all. A request for each takes many times as long over a slow link.
    async fetchActiveDevicesAtOnce() {
      if (this.loadingActiveDevices.numberOfOutstandingLoadRequests > 2) {
        console.log('Suppressing fetchActiveDevicesAtOnce due to WSAPI delays');
        return;
      }
      this.loadingActiveDevices.numberOfOutstandingLoadRequests++;
      try {
        const devices = await fetchAllDevices();
        this.rolledUpDeviceIDs.clear();
        for (const d of devices) {
          pendingDeviceUpdates_.delete(d.id); // older than d
          if (!Equals(d, this.deviceDetails[d.id])) {
            this.deviceDetails[d.id] = d;
          }
          this.rolledUpDeviceIDs.add(d.id);
        }
        this.loadingActiveDevices.numberOfTimesLoaded++;
        this.lastSuccessfulAPICall = new Date();
      } finally {
        this.loadingActiveDevices.numberOfOutstandingLoadRequests--;
      }
    },
    // storeInBatch: store a change with the other queued fetches' (kQueuedDeviceUpdatesInterval_), not at once;
    // fresh: past the browser's cache (fetchDevice)
    async fetchDevice(i: string, storeInBatch = false, fresh = false) {
      if (this.loadingDeviceDetailsForID.has(i)) {
        console.log(
          `Suppressing fetchDevice ${i} since in progress (throttling)`
        );
      } else {
        this.loadingDeviceDetailsForID.add(i);
        try {
          // Suprising and disapointing that Equals optimization helps so much
          // I would have expected Pinia to do this check
          const r = await fetchDevice(i, fresh);
          if (
            !Equals(r, pendingDeviceUpdates_.get(i) ?? this.deviceDetails[i])
          ) {
            if (kCompileTimeConfiguration.DEBUG_MODE) {
              console.log('new device value: named=', r.name);
            }
            if (storeInBatch) {
              pendingDeviceUpdates_.set(i, r);
              if (pendingDeviceUpdatesTimer_ === undefined) {
                pendingDeviceUpdatesTimer_ = setTimeout(
                  () => this.storePendingDeviceUpdates(),
                  kQueuedDeviceUpdatesInterval_
                );
              }
            } else {
              pendingDeviceUpdates_.delete(i); // older than r
              this.deviceDetails[i] = r;
              this.lastSuccessfulAPICall = new Date();
            }
          }
        } finally {
          this.loadingDeviceDetailsForID.delete(i);
        }
      }
    },
    // after a change to device i (its user settings): fetched past the browser's cache, and stored at once
    async refetchDevice(i: string) {
      return this.fetchDevice(i, false, true);
    },
    async fetchDevices(ids: Array<string>) {
      ids.forEach(async (i) => this.fetchDevice(i));
    },
    // Like fetchDevices, but for a list of any length: kMaxQueuedDeviceFetchesInFlight_ workers each start the next
    // fetch as one completes. An ID already queued keeps its place, so a poll that comes before the last one's queue
    // has drained (a slow link) starves none. Fetches outside the queue (fetchDevice, fetchDevices) do not wait behind it.
    fetchDevicesQueued(ids: Array<string>) {
      ids.forEach((i) => queuedDeviceFetches_.add(i));
      while (
        numberOfDeviceFetchWorkers_ < kMaxQueuedDeviceFetchesInFlight_ &&
        queuedDeviceFetches_.size > 0
      ) {
        ++numberOfDeviceFetchWorkers_;
        (async () => {
          try {
            for (
              let i = takeFirst_(queuedDeviceFetches_);
              i !== undefined;
              i = takeFirst_(queuedDeviceFetches_)
            ) {
              try {
                await this.fetchDevice(i, true);
              } catch {
                // fetchDevice has logged it
              }
            }
          } finally {
            --numberOfDeviceFetchWorkers_;
          }
        })();
      }
    },
    storePendingDeviceUpdates() {
      pendingDeviceUpdatesTimer_ = undefined;
      if (pendingDeviceUpdates_.size > 0) {
        pendingDeviceUpdates_.forEach((d, i) => (this.deviceDetails[i] = d));
        pendingDeviceUpdates_.clear();
        this.lastSuccessfulAPICall = new Date();
      }
    },
  },
});
