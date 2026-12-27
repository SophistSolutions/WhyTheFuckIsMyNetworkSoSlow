/**
 *  What a series measures, and so its unit (Model.h's Measurements::Series::Kind)
 */
export type MeasurementKind =
  | 'Gateway' // round-trip time, ms
  | 'Gateway-By-Link' // the same, over one of several links to that network (wired and Wi-Fi), ms
  | 'ISP' // round-trip time to the ISP's first router, ms
  | 'Internet' // round-trip time to a public host, ms
  | 'Device' // round-trip time to a device the user watches, ms
  | 'DNS' // time to look up a made-up name, which no cache knows, ms
  | 'DNS-Popular' // time to look up a name many use, often cached, ms
  | 'WiFi-Signal-Quality' // %
  | 'WiFi-Receive-Rate' // bit/s
  | 'WiFi-Transmit-Rate' // bit/s
  | 'Bytes-Received' // per second
  | 'Bytes-Sent' // per second
  | 'Errors' // per second
  | 'Packets-Dropped' // per second
  | 'TCP-Retransmits'; // per second

/**
 *  One series' samples of the last hour - each probe's round-trip time, or each value read from the OS - oldest first:
 *  the Nth taken seconds[N] after start, its value values[N], null where not answered (Model.h's Measurements::Recent).
 *  WTF keeps them in memory: none from before it started.
 */
export interface IMeasurementRecent {
  series: IMeasurementSeries;
  start: string; // ISO 8601
  seconds: number[];
  values: (number | null)[];
}

/**
 *  How a hop or a watched device is doing (Model.h's Measurements::Health::Status)
 */
export type HealthStatus =
  | 'None' // not probed in the last 15 minutes
  | 'Normal' // neither slow nor losing more than a few pings
  | 'Slow' // slower than usual, or losing some pings
  | 'Bad' // very slow, or losing many
  | 'Down'; // probed, and nothing answered

/**
 *  A hop or a watched device, judged from its probes of the last 15 minutes (Model.h's Measurements::Health::Probed)
 */
export interface IProbedHealth {
  kind: MeasurementKind;
  targets?: string[]; // what was probed
  status: HealthStatus; // the worse of roundTripTrouble and lossTrouble, Normal if neither is there
  roundTrip?: number; // ms: the median of the probes answered
  lossPercent?: number;
  roundTripTrouble?: 'Slow' | 'Bad'; // how slow it is, whatever it loses; missing if it is not
  lossTrouble?: 'Slow' | 'Bad'; // how bad its loss is, however fast it answers the others; missing if it is not
  usual?: number; // ms: its round trip in the best quarter of the hours of the last two weeks - none with under a day of them
  soFar?: number; // ms: the same on its first day, after an hour: stands in for usual
  slowAbove: number; // ms: the round trip past which it is slow - from usual or soFar; without either, badAbove
  badAbove: number; // ms: and bad - fixed for its kind, whatever is usual (a public host's higher, by how far away it is)
}

/**
 *  How a network is doing now: its hops on the way out, each as it bears on the traffic out; each public host, judged by
 *  itself (the Internet hop is judged from them); each device watched on it; and the nearest hop not normal, where any
 *  trouble starts. GET /api/v1/networks/{id}/health (Model.h's Measurements::Health)
 */
export interface INetworkHealth {
  hops: IProbedHealth[]; // Gateway, ISP, Internet, in that order - then DNS
  publicHosts?: IProbedHealth[];
  watchedDevices?: IProbedHealth[];
  status: HealthStatus;
  troubleAt?: MeasurementKind;
}

/**
 *  How a network was doing in a quarter of an hour of the past, judged as now, by the same usuals.
 *  GET /api/v1/networks/{id}/health/history (Model.h's Measurements::PastHealth)
 */
export interface INetworkPastHealth extends INetworkHealth {
  when: { lowerBound: string; upperBound: string }; // ISO 8601
}

/**
 *  What a measurement series measures, labeled by what was seen (Model.h's Measurements::Series)
 */
export interface IMeasurementSeries {
  kind: MeasurementKind;
  interfaces?: string[];
  networkAddresses?: string[];
  gateways?: string[];
  gatewayHardwareAddresses?: string[];
  target?: string; // what is probed - none for DNS lookups, and what is read from the OS
  targetHardwareAddress?: string; // for Wi-Fi, the access point's (its BSSID)
  ssid?: string; // for Wi-Fi, the network's name
}

/**
 *  One day (UTC) of one measurement series, its intervals' values by column - the Nth the interval starting N intervals
 *  after midnight UTC, null where none was measured. Values are in the series' unit (MeasurementKind).
 *  GET /api/v1/measurements?day= (Model.h's Measurements::Day)
 */
export interface IMeasurementDay {
  id: string;
  observer: string;
  series: IMeasurementSeries;
  day: string;
  intervalSeconds: number;
  tried?: (number | null)[]; // probes sent, or samples read
  answered?: (number | null)[]; // probes answered, or samples that gave a value
  min?: (number | null)[];
  average?: (number | null)[];
  max?: (number | null)[];
  p95?: (number | null)[];
  jitter?: (number | null)[]; // probed series only
}
