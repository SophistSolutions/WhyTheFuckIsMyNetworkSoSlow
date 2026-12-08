/**
 *  What a measurement series measures, labeled by what was seen (Model.h's Measurements::Series)
 */
export interface IMeasurementSeries {
  kind: 'Gateway' | 'Internet';
  interfaces?: string[];
  networkAddresses?: string[];
  gateways?: string[];
  gatewayHardwareAddresses?: string[];
  target: string;
}

/**
 *  One day (UTC) of one measurement series, its intervals' values by column - the Nth the interval starting N intervals
 *  after midnight UTC, null where none was measured. Round-trip times are in milliseconds. GET /api/v1/measurements?day=
 *  (Model.h's Measurements::Day)
 */
export interface IMeasurementDay {
  id: string;
  observer: string;
  series: IMeasurementSeries;
  day: string;
  intervalSeconds: number;
  tried?: (number | null)[];
  answered?: (number | null)[];
  minMS?: (number | null)[];
  averageMS?: (number | null)[];
  maxMS?: (number | null)[];
  p95MS?: (number | null)[];
  jitterMS?: (number | null)[];
}
