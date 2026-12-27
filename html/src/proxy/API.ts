import { DateTime } from 'luxon';

import {
  DeviceConnection,
  IDevice,
  IDeviceHistoryRow,
} from '../models/device/IDevice';
import {
  ISortBy,
  SearchSpecification,
} from '../models/device/SearchSpecification';
import { IAbout } from '../models/IAbout';
import { IEvent } from '../models/IEvent';
import { IInstanceSettings, ISettings } from '../models/ISettings';
import {
  IMeasurementDay,
  IMeasurementRecent,
  INetworkHealth,
  INetworkPastHealth,
} from '../models/IMeasurements';
import { INetwork, INetworkHistoryRow } from '../models/network/INetwork';
import {
  INetworkInterface,
  INetworkInterfaceHistoryRow,
} from '../models/network/INetworkInterface';

import { gRuntimeConfiguration } from 'boot/configuration';

import { Logger } from '../utils/Logger';
import { IDateTimeRange } from 'src/models/common/IDateTimeRange';
import { IHistoryRowFields } from 'src/models/common/IHistoryRow';

import { kCompileTimeConfiguration } from '../config/config';
import { requestEnded, requestStarted } from '../utils/ServerContact';

// On Chrome, CORS frequently fails - not sure why. In chrome debugger, Access-Control-Allow-Origin
// lines not showing up but do in other browsers (edge)
// --LGP 2022-11-24
//const kFetchOptions_: RequestInit = { mode: 'no-cors' };
// I BELIEVE this was fixed by:
//      https://github.com/SophistSolutions/Stroika/commit/cf5a8c8537b0f954729a0911cea51c333ad428de
const kFetchOptions_: RequestInit = {};

// fetch, telling ServerContact whether WTF answered
async function fetch_(
  input: RequestInfo | URL,
  init?: RequestInit
): Promise<Response> {
  const token = requestStarted();
  try {
    const response = await fetch(input, init);
    requestEnded(
      token,
      response.status >= 500
        ? `WTF answers ${response.status} ${response.statusText}`.trim()
        : undefined
    );
    return response;
  } catch (e) {
    requestEnded(token, 'no answer from WTF');
    throw e;
  }
}

function throwIfError_(response: Response): Response {
  if (response.status >= 400 && response.status < 500) {
    throw new Error('Client Request Error from the Server');
  }
  if (response.status >= 500 && response.status < 600) {
    throw new Error(`Server Error ${response.status}`);
  }
  if (!response.ok) {
    throw new Error(
      `Server Error status: ${response.status}, type:${response.type}`
    );
  }
  return response;
}

// as throwIfError_, but with the server's reason, where it refuses what it was sent
async function throwIfRefused_(response: Response): Promise<Response> {
  if (response.status >= 400 && response.status < 500) {
    // the server says why, as "HTTP exception: status 400 (why)"
    const text = (await response.text()).trim();
    const why = /^HTTP exception: status \d+ \((.*)\)$/s.exec(text);
    throw new Error(why ? why[1] : text);
  }
  return throwIfError_(response);
}

export async function fetchNetworks(): Promise<string[]> {
  try {
    const response: Response = await fetch_(
      `${gRuntimeConfiguration.API_ROOT}/api/v1/networks`,
      kFetchOptions_
    );
    throwIfError_(response);
    const data = (await response.json()) as string[];
    // should validate array of strings (using json schema)
    if (!Array.isArray(data)) {
      throw new Error('Server Data Format Error');
    }
    return data;
  } catch (e) {
    Logger.error(e);
    throw e;
  }
}

function jsonPatch2IDateRange_(d: IDateTimeRange) {
  if (d.upperBound) {
    d.upperBound = DateTime.fromISO(
      d.upperBound as unknown as string
    ).toJSDate();
  }
  if (d.lowerBound) {
    d.lowerBound = DateTime.fromISO(
      d.lowerBound as unknown as string
    ).toJSDate();
  }
}
// munge json in place to valid INetwork
function jsonPatch2INetwork_(n: INetwork) {
  if (n.seen) {
    jsonPatch2IDateRange_(n.seen);
  }
}
// munge json in place to valid IDevice
function jsonPatch2IDevice_(d: IDevice) {
  // fixup urls that are relative to be relative to the WSAPI
  if (d.icon) {
    d.icon = new URL(d.icon, gRuntimeConfiguration.API_ROOT);
  }
  // Compute the derived name field
  if (d.names && d.names.length >= 1) {
    d.name = d.names[0].name;
  } else {
    d.name = ''; // So we don't fail later - can assume d.name valid string (but should debug any data where we get this)
    // @tod only log if Vue.config.devtools???
    if (kCompileTimeConfiguration.DEBUG_MODE) {
      console.log(`got bad device record with no names, and id=${d.id}`);
    }
  }
  // Compute the seen.Ever 'virtual field'
  if (d.seen) {
    let mn: Date | undefined;
    let mx: Date | undefined;
    for (const [key, value] of Object.entries(d.seen)) {
      jsonPatch2IDateRange_(value);
      if (mn == undefined) {
        mn = value.lowerBound;
      } else if (
        value.lowerBound != undefined &&
        value.lowerBound.getTime() - mn.getTime() < 0
      ) {
        mn = value.lowerBound;
      }
      if (mx == undefined) {
        mx = value.upperBound;
      } else if (
        value.upperBound != undefined &&
        value.upperBound.getTime() - mx.getTime() > 0
      ) {
        mx = value.upperBound;
      }
    }
    d.seen.Ever = { lowerBound: mn, upperBound: mx };
  }
}

export async function fetchNetwork(id: string): Promise<INetwork> {
  try {
    const response: Response = await fetch_(
      `${gRuntimeConfiguration.API_ROOT}/api/v1/networks/${id}`,
      kFetchOptions_
    );
    throwIfError_(response);
    const data = (await response.json()) as INetwork;
    // Could enhance validation (using json schema)
    if (typeof data !== 'object') {
      throw new Error('Server Data Format Error');
    }
    jsonPatch2INetwork_(data);
    return data;
  } catch (e) {
    Logger.error(e);
    throw e;
  }
}

// every network, with its details (GET /api/v1/networks?recurse=true)
export async function fetchAllNetworks(): Promise<INetwork[]> {
  try {
    const response: Response = await fetch_(
      `${gRuntimeConfiguration.API_ROOT}/api/v1/networks?recurse=true`,
      kFetchOptions_
    );
    throwIfError_(response);
    const data = (await response.json()) as INetwork[];
    if (!Array.isArray(data)) {
      throw new Error('Server Data Format Error');
    }
    data.forEach(jsonPatch2INetwork_);
    return data;
  } catch (e) {
    Logger.error(e);
    throw e;
  }
}

export async function fetchAllActiveNetworkInterfaces(): Promise<string[]> {
  try {
    const response: Response = await fetch_(
      `${gRuntimeConfiguration.API_ROOT}/api/v1/network-interfaces`,
      kFetchOptions_
    );
    throwIfError_(response);
    const data = (await response.json()) as string[];
    return data;
  } catch (e) {
    Logger.error(e);
    throw e;
  }
}

// every network interface, with its details (GET /api/v1/network-interfaces?recurse=true)
export async function fetchNetworkInterfaces(): Promise<INetworkInterface[]> {
  try {
    const response: Response = await fetch_(
      `${gRuntimeConfiguration.API_ROOT}/api/v1/network-interfaces?recurse=true`,
      kFetchOptions_
    );
    throwIfError_(response);
    const data = (await response.json()) as INetworkInterface[];
    if (!Array.isArray(data)) {
      throw new Error('Server Data Format Error');
    }
    return data;
  } catch (e) {
    Logger.error(e);
    throw e;
  }
}

export async function fetchNetworkInterface(
  id: string
): Promise<INetworkInterface> {
  try {
    const response: Response = await fetch_(
      `${gRuntimeConfiguration.API_ROOT}/api/v1/network-interfaces/${id}`,
      kFetchOptions_
    );
    throwIfError_(response);
    const data = (await response.json()) as INetworkInterface;
    // Could enhance validation (using json schema)
    if (typeof data !== 'object') {
      throw new Error('Server Data Format Error');
    }
    return data;
  } catch (e) {
    Logger.error(e);
    throw e;
  }
}

// the history of the rollup kind/id (GET /api/v1/{kind}/{id}/history), each row munged in place as patchObject munges its
// kind's objects, and its when made dates
async function fetchHistory_<ROW extends IHistoryRowFields>(
  kind: string,
  id: string,
  patchObject: (row: ROW) => void
): Promise<ROW[]> {
  try {
    const response: Response = await fetch_(
      `${gRuntimeConfiguration.API_ROOT}/api/v1/${kind}/${id}/history`,
      kFetchOptions_
    );
    throwIfError_(response);
    const data = (await response.json()) as ROW[];
    if (!Array.isArray(data)) {
      throw new Error('Server Data Format Error');
    }
    data.forEach((row) => {
      patchObject(row);
      if (row.when) {
        jsonPatch2IDateRange_(row.when);
      }
    });
    return data;
  } catch (e) {
    Logger.error(e);
    throw e;
  }
}

export async function fetchDeviceHistory(
  id: string
): Promise<IDeviceHistoryRow[]> {
  return fetchHistory_<IDeviceHistoryRow>('devices', id, jsonPatch2IDevice_);
}

export async function fetchNetworkHistory(
  id: string
): Promise<INetworkHistoryRow[]> {
  return fetchHistory_<INetworkHistoryRow>('networks', id, jsonPatch2INetwork_);
}

export async function fetchNetworkInterfaceHistory(
  id: string
): Promise<INetworkInterfaceHistoryRow[]> {
  return fetchHistory_<INetworkInterfaceHistoryRow>(
    'network-interfaces',
    id,
    () => undefined
  );
}

// false: it could not, as WTF has not seen the device since it started
export async function rescanDevice(deviceID: string): Promise<boolean> {
  try {
    const response: Response = await fetch_(
      `${gRuntimeConfiguration.API_ROOT}/api/v1/operations/scan/FullRescan?deviceID=${deviceID}`,
      kFetchOptions_
    );
    throwIfError_(response);
    return (await response.json()) !== false;
  } catch (e) {
    Logger.error(e);
    throw e;
  }
}

// a device or a network, by ID, whose measurements to fetch
export type MeasurementsOf = { device: string } | { network: string };

// the measurement day documents of day (UTC, YYYY-MM-DD) - one per series and interval length; of a device or network,
// those of the series measuring it
export async function fetchMeasurements(
  day: string,
  of?: MeasurementsOf
): Promise<IMeasurementDay[]> {
  const path =
    of === undefined
      ? 'measurements'
      : 'device' in of
      ? `devices/${of.device}/measurements`
      : `networks/${of.network}/measurements`;
  try {
    const response: Response = await fetch_(
      `${gRuntimeConfiguration.API_ROOT}/api/v1/${path}?day=${day}`,
      kFetchOptions_
    );
    throwIfError_(response);
    const data = (await response.json()) as IMeasurementDay[];
    if (!Array.isArray(data)) {
      throw new Error('Server Data Format Error');
    }
    return data;
  } catch (e) {
    Logger.error(e);
    throw e;
  }
}

// every measurement series' samples of the last hour (kept in memory, so none from before WTF started); of a device or
// network, those of the series measuring it
export async function fetchRecentMeasurements(
  of?: MeasurementsOf
): Promise<IMeasurementRecent[]> {
  const path =
    of === undefined
      ? 'measurements/recent'
      : 'device' in of
      ? `devices/${of.device}/measurements/recent`
      : `networks/${of.network}/measurements/recent`;
  try {
    const response: Response = await fetch_(
      `${gRuntimeConfiguration.API_ROOT}/api/v1/${path}`,
      kFetchOptions_
    );
    throwIfError_(response);
    const data = (await response.json()) as IMeasurementRecent[];
    if (!Array.isArray(data)) {
      throw new Error('Server Data Format Error');
    }
    return data;
  } catch (e) {
    Logger.error(e);
    throw e;
  }
}

// how the network is doing now: its hops on the way out and the devices watched on it, each judged against its usual
export async function fetchNetworkHealth(
  networkID: string
): Promise<INetworkHealth> {
  try {
    const response: Response = await fetch_(
      `${gRuntimeConfiguration.API_ROOT}/api/v1/networks/${networkID}/health`,
      kFetchOptions_
    );
    throwIfError_(response);
    const data = (await response.json()) as INetworkHealth;
    if (!Array.isArray(data.hops)) {
      throw new Error('Server Data Format Error');
    }
    return data;
  } catch (e) {
    Logger.error(e);
    throw e;
  }
}

// how it was doing in each quarter of an hour of the last 24 hours it was measured in - or of day (UTC, YYYY-MM-DD); for the
// first minutes after WTF starts, none
export async function fetchNetworkPastHealth(
  networkID: string,
  day?: string
): Promise<INetworkPastHealth[]> {
  try {
    const response: Response = await fetch_(
      `${
        gRuntimeConfiguration.API_ROOT
      }/api/v1/networks/${networkID}/health/history${day ? `?day=${day}` : ''}`,
      kFetchOptions_
    );
    throwIfError_(response);
    const data = (await response.json()) as INetworkPastHealth[];
    if (!Array.isArray(data)) {
      throw new Error('Server Data Format Error');
    }
    return data;
  } catch (e) {
    Logger.error(e);
    throw e;
  }
}

// what the user says happened, on any network, oldest first
export async function fetchEvents(): Promise<IEvent[]> {
  try {
    const response: Response = await fetch_(
      `${gRuntimeConfiguration.API_ROOT}/api/v1/events`,
      kFetchOptions_
    );
    throwIfError_(response);
    const data = (await response.json()) as IEvent[];
    if (!Array.isArray(data)) {
      throw new Error('Server Data Format Error');
    }
    return data;
  } catch (e) {
    Logger.error(e);
    throw e;
  }
}

// adds an event, or changes the one with its ID, if it has one - or throws, with the server's reason when it refuses it
export async function storeEvent(event: IEvent): Promise<void> {
  const events = `${gRuntimeConfiguration.API_ROOT}/api/v1/events`;
  try {
    const response: Response = await fetch_(
      event.id ? `${events}/${event.id}` : events,
      {
        ...kFetchOptions_,
        method: event.id ? 'PUT' : 'POST',
        headers: {
          'Content-Type': 'application/json',
        },
        body: JSON.stringify(event),
      }
    );
    await throwIfRefused_(response);
  } catch (e) {
    Logger.error(e);
    throw e;
  }
}

export async function deleteEvent(id: string): Promise<void> {
  try {
    const response: Response = await fetch_(
      `${gRuntimeConfiguration.API_ROOT}/api/v1/events/${id}`,
      { ...kFetchOptions_, method: 'DELETE' }
    );
    await throwIfRefused_(response);
  } catch (e) {
    Logger.error(e);
    throw e;
  }
}

export async function fetchSettings(): Promise<ISettings> {
  try {
    const response: Response = await fetch_(
      `${gRuntimeConfiguration.API_ROOT}/api/v1/settings`,
      kFetchOptions_
    );
    throwIfError_(response);
    return (await response.json()) as ISettings;
  } catch (e) {
    Logger.error(e);
    throw e;
  }
}

// the settings as stored - or throws, with the server's reason when it refuses them
export async function putSettings(settings: ISettings): Promise<ISettings> {
  try {
    const response: Response = await fetch_(
      `${gRuntimeConfiguration.API_ROOT}/api/v1/settings`,
      {
        ...kFetchOptions_,
        method: 'PUT',
        headers: {
          'Content-Type': 'application/json',
        },
        body: JSON.stringify(settings),
      }
    );
    await throwIfRefused_(response);
    return (await response.json()) as ISettings;
  } catch (e) {
    Logger.error(e);
    throw e;
  }
}

export async function fetchInstanceSettings(): Promise<IInstanceSettings> {
  try {
    const response: Response = await fetch_(
      `${gRuntimeConfiguration.API_ROOT}/api/v1/settings/instance`,
      kFetchOptions_
    );
    throwIfError_(response);
    return (await response.json()) as IInstanceSettings;
  } catch (e) {
    Logger.error(e);
    throw e;
  }
}

async function patchCallHelper_(url: string, ops: object[]): Promise<void> {
  try {
    const response: Response = await fetch_(url, {
      ...kFetchOptions_,
      method: 'PATCH',
      headers: {
        'Content-Type': 'application/json',
      },
      body: JSON.stringify(ops),
    });
    throwIfError_(response);
  } catch (e) {
    Logger.error(e);
    throw e;
  }
}

export async function patchDeviceUserProps_name(
  id: string,
  newName: string | null
): Promise<void> {
  const ops = [];
  if (newName) {
    ops.push({ op: 'add', path: '/userOverrides/name', value: newName });
  } else {
    ops.push({ op: 'remove', path: '/userOverrides/name' });
  }
  return await patchCallHelper_(
    `${gRuntimeConfiguration.API_ROOT}/api/v1/devices/${id}`,
    ops
  );
}

export async function patchDeviceUserProps_notes(
  id: string,
  newNotes: string | null
): Promise<void> {
  const ops = [];
  if (newNotes) {
    ops.push({ op: 'add', path: '/userOverrides/notes', value: newNotes });
  } else {
    ops.push({ op: 'remove', path: '/userOverrides/notes' });
  }
  return await patchCallHelper_(
    `${gRuntimeConfiguration.API_ROOT}/api/v1/devices/${id}`,
    ops
  );
}

export async function patchDeviceUserProps_tags(
  id: string,
  newNotes: string[] | null
): Promise<void> {
  const ops = [];
  if (newNotes) {
    ops.push({ op: 'add', path: '/userOverrides/tags', value: newNotes });
  } else {
    ops.push({ op: 'remove', path: '/userOverrides/tags' });
  }
  return await patchCallHelper_(
    `${gRuntimeConfiguration.API_ROOT}/api/v1/devices/${id}`,
    ops
  );
}

// watched: probed with every measurement burst - stored only while true
export async function patchDeviceUserProps_watch(
  id: string,
  watch: boolean
): Promise<void> {
  const ops = watch
    ? [{ op: 'add', path: '/userOverrides/watch', value: true }]
    : [{ op: 'remove', path: '/userOverrides/watch' }];
  return await patchCallHelper_(
    `${gRuntimeConfiguration.API_ROOT}/api/v1/devices/${id}`,
    ops
  );
}

// null: let WTF guess
export async function patchDeviceUserProps_connection(
  id: string,
  connection: DeviceConnection | null
): Promise<void> {
  const ops = connection
    ? [{ op: 'add', path: '/userOverrides/connection', value: connection }]
    : [{ op: 'remove', path: '/userOverrides/connection' }];
  return await patchCallHelper_(
    `${gRuntimeConfiguration.API_ROOT}/api/v1/devices/${id}`,
    ops
  );
}

export async function patchNetworkUserProps_name(
  id: string,
  newName: string | null
): Promise<void> {
  const ops = [];
  if (newName) {
    ops.push({ op: 'add', path: '/userOverrides/name', value: newName });
  } else {
    ops.push({ op: 'remove', path: '/userOverrides/name' });
  }
  return await patchCallHelper_(
    `${gRuntimeConfiguration.API_ROOT}/api/v1/networks/${id}`,
    ops
  );
}

export async function patchNetworkUserProps_notes(
  id: string,
  newNotes: string | null
): Promise<void> {
  const ops = [];
  if (newNotes) {
    ops.push({ op: 'add', path: '/userOverrides/notes', value: newNotes });
  } else {
    ops.push({ op: 'remove', path: '/userOverrides/notes' });
  }
  return await patchCallHelper_(
    `${gRuntimeConfiguration.API_ROOT}/api/v1/networks/${id}`,
    ops
  );
}

export async function fetchDevices(
  searchCriteria?: ISortBy
): Promise<string[]> {
  // @todo make these search params depend on parameters,
  // and especially make compareNetwork depend on current active network
  // (and maybe sometimes omit)
  const searchSpecification: ISortBy[] = [];
  if (!searchCriteria) {
    // if no criteria specified, let WSAPI return defaults...
    // searchSpecification.push({ by: SortFieldEnum.ADDRESS, ascending: true });
    // searchSpecification.push({ by: SortFieldEnum.TYPE, ascending: true });
    // searchSpecification.push({ by: SortFieldEnum.PRIORITY, ascending: true });
  } else {
    searchSpecification.push(searchCriteria);
  }
  const searchSpecs = new SearchSpecification(searchSpecification);
  const url = searchCriteria
    ? `${gRuntimeConfiguration.API_ROOT}/api/v1/devices?sort=${encodeURI(
        JSON.stringify(searchSpecs)
      )}`
    : `${gRuntimeConfiguration.API_ROOT}/api/v1/devices`;
  try {
    const response: Response = await fetch_(url, kFetchOptions_);
    throwIfError_(response);
    const data = await response.json();
    // should validate array of strings (using json schema)
    if (!Array.isArray(data)) {
      throw new Error('Server Data Format Error');
    }
    return data;
  } catch (e) {
    Logger.error(e);
    throw e;
  }
}

// every device, with its details (GET /api/v1/devices?recurse=true)
export async function fetchAllDevices(): Promise<IDevice[]> {
  try {
    const response: Response = await fetch_(
      `${gRuntimeConfiguration.API_ROOT}/api/v1/devices?recurse=true`,
      kFetchOptions_
    );
    throwIfError_(response);
    const data = (await response.json()) as IDevice[];
    if (!Array.isArray(data)) {
      throw new Error('Server Data Format Error');
    }
    data.forEach(jsonPatch2IDevice_);
    return data;
  } catch (e) {
    Logger.error(e);
    throw e;
  }
}

// fresh: past the browser's cache, which the API lets keep a device for seconds - as after a change to it
export async function fetchDevice(id: string, fresh = false): Promise<IDevice> {
  try {
    const response: Response = await fetch_(
      `${gRuntimeConfiguration.API_ROOT}/api/v1/devices/${id}`,
      fresh ? { ...kFetchOptions_, cache: 'no-cache' } : kFetchOptions_
    );
    throwIfError_(response);
    const data = (await response.json()) as IDevice; // could embellish validation here
    jsonPatch2IDevice_(data);
    return data;
  } catch (e) {
    Logger.error(e);
    throw e;
  }
}

export async function fetchAboutInfo(): Promise<IAbout> {
  try {
    const response: Response = await fetch_(
      `${gRuntimeConfiguration.API_ROOT}/api/v1/about`,
      kFetchOptions_
    );
    throwIfError_(response);
    const data = (await response.json()) as IAbout; // could embellish validation here
    return data;
  } catch (e) {
    Logger.error(e);
    throw e;
  }
}
