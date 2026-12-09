/**
 *  What a series measures, and so its unit (Model.h's Measurements::Series::Kind)
 */
export type MeasurementKind =
  | 'Gateway' // round-trip time, ms
  | 'ISP' // round-trip time to the ISP's first router, ms
  | 'Internet' // round-trip time to a public host, ms
  | 'Device' // round-trip time to a device the user watches, ms
  | 'WiFi-Signal-Quality' // %
  | 'WiFi-Receive-Rate' // bit/s
  | 'WiFi-Transmit-Rate' // bit/s
  | 'Bytes-Received' // per second
  | 'Bytes-Sent' // per second
  | 'Errors' // per second
  | 'Packets-Dropped' // per second
  | 'TCP-Retransmits'; // per second

/**
 *  What a measurement series measures, labeled by what was seen (Model.h's Measurements::Series)
 */
export interface IMeasurementSeries {
  kind: MeasurementKind;
  interfaces?: string[];
  networkAddresses?: string[];
  gateways?: string[];
  gatewayHardwareAddresses?: string[];
  target?: string; // what is probed - none for what is read from the OS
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
