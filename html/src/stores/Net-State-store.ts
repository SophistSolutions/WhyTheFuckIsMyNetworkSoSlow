import { defineStore } from 'pinia';
import { Ref } from 'vue';

import { INetwork } from '../models/network/INetwork';
import { INetworkInterface } from '../models/network/INetworkInterface';

import { IDevice } from '../models/device/IDevice';
import { IAbout } from '../models/IAbout';
import { Equals } from '../utils/Objects';
import {
  fetchAboutInfo,
  fetchAllDevices,
  fetchAllNetworks,
  fetchDevice,
  fetchNetwork,
  fetchNetworkInterface,
} from '../proxy/API';

import { kCompileTimeConfiguration } from '../config/config';

// @todo perhaps add in 'lasttimerequested' and 'lastTimeSuccessfulResponse' and throttle/dont request
// (not sure where in model) if outtsanding requests etc) and maybe show in UI if data stale
interface ILoading {
  numberOfTimesLoaded: number;
  numberOfOutstandingLoadRequests: number;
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
    // One request brings every network's details with it: over a slow link, a request for each takes many times as long
    async fetchAvailableNetworks() {
      if (this.loadingActiveNetworks.numberOfOutstandingLoadRequests > 2) {
        console.log('Suppressing fetchAvailableNetworks due to WSAPI delays');
        return;
      }
      this.loadingActiveNetworks.numberOfOutstandingLoadRequests++;
      try {
        const networks = await fetchAllNetworks();
        this.rolledUpAvailableNetworkIDs.clear();
        for (const n of networks) {
          if (!Equals(n, this.networkDetails[n.id])) {
            this.networkDetails[n.id] = n;
          }
          this.rolledUpAvailableNetworkIDs.add(n.id);
        }
        this.loadingActiveNetworks.numberOfTimesLoaded++;
        this.lastSuccessfulAPICall = new Date();
      } finally {
        this.loadingActiveNetworks.numberOfOutstandingLoadRequests--;
      }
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
    // One request brings every device's details with it, as fetchAvailableNetworks'
    async fetchActiveDevices() {
      if (this.loadingActiveDevices.numberOfOutstandingLoadRequests > 2) {
        console.log('Suppressing fetchActiveDevices due to WSAPI delays');
        return;
      }
      this.loadingActiveDevices.numberOfOutstandingLoadRequests++;
      try {
        const devices = await fetchAllDevices();
        this.rolledUpDeviceIDs.clear();
        for (const d of devices) {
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
    // fresh: past the browser's cache (fetchDevice)
    async fetchDevice(i: string, fresh = false) {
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
          if (!Equals(r, this.deviceDetails[i])) {
            if (kCompileTimeConfiguration.DEBUG_MODE) {
              console.log('new device value: named=', r.name);
            }
            this.deviceDetails[i] = r;
            this.lastSuccessfulAPICall = new Date();
          }
        } finally {
          this.loadingDeviceDetailsForID.delete(i);
        }
      }
    },
    // after a change to device i (its user settings): fetched past the browser's cache
    async refetchDevice(i: string) {
      return this.fetchDevice(i, true);
    },
    async fetchDevices(ids: Array<string>) {
      ids.forEach(async (i) => this.fetchDevice(i));
    },
  },
});
