/**
 *  Shows how a network is doing now. The judging is the backend's (GET /api/v1/networks/{id}/health: each hop and
 *  watched device against its own usual round trip); here are the verdict's words, the colors, and each hop's bursts of
 *  the last hour for a sparkline, from its samples (GET .../measurements/recent).
 */
import {
  HealthStatus,
  IMeasurementRecent,
  INetworkHealth,
  MeasurementKind,
} from 'src/models/IMeasurements';

// The hops on the way out, then DNS - which is not one, but is judged as they are
export type HopKind = 'Gateway' | 'ISP' | 'Internet' | 'DNS';
export const kHops: HopKind[] = ['Gateway', 'ISP', 'Internet', 'DNS'];

// Probes further apart than this are in different bursts
const kBurstGapMS_ = 60 * 1000;

export interface ISample {
  t: number; // ms since the epoch
  value: number | null; // null: not answered
}

// The samples of every series of kind, in time order
export function samplesOf(
  recent: IMeasurementRecent[],
  kind: MeasurementKind
): ISample[] {
  const result: ISample[] = [];
  for (const r of recent.filter((r) => r.series.kind === kind)) {
    const start = Date.parse(r.start);
    r.seconds.forEach((s, i) =>
      result.push({ t: start + s * 1000, value: r.values[i] })
    );
  }
  return result.sort((a, b) => a.t - b.t);
}

// Samples in groups: a new group where the gap to the one before is over maxGapMS
export function groupByGaps(samples: ISample[], maxGapMS: number): ISample[][] {
  const result: ISample[][] = [];
  samples.forEach((s, i) => {
    if (i === 0 || s.t - samples[i - 1].t > maxGapMS) {
      result.push([]);
    }
    result[result.length - 1].push(s);
  });
  return result;
}

function median_(vs: number[]): number | undefined {
  if (vs.length === 0) {
    return undefined;
  }
  const sorted = [...vs].sort((a, b) => a - b);
  const m = Math.floor(sorted.length / 2);
  return sorted.length % 2 === 1 ? sorted[m] : (sorted[m - 1] + sorted[m]) / 2;
}

export interface IBurst {
  t: number; // its first probe's: ms since the epoch
  roundTripMS: number | null; // the median answered; null if none was
  probes: number;
  lost: number; // how many probes were not answered
}

// Each burst of the last hour of the series of kind (of a watched device, those probing target), oldest first
export function burstsOf(
  recent: IMeasurementRecent[],
  kind: MeasurementKind,
  target?: string
): IBurst[] {
  const samples = samplesOf(
    recent.filter((r) => target === undefined || r.series.target === target),
    kind
  );
  return groupByGaps(samples, kBurstGapMS_).map((b) => ({
    t: b[0].t,
    roundTripMS:
      median_(b.flatMap((s) => (s.value === null ? [] : [s.value]))) ?? null,
    probes: b.length,
    lost: b.filter((s) => s.value === null).length,
  }));
}

// The verdict in words: where any trouble starts
export function verdictText(health: INetworkHealth): string {
  const down = health.status === 'Down';
  switch (health.troubleAt) {
    case 'Gateway':
      return down
        ? 'Down: no answer from your router'
        : 'Slow: your Wi-Fi or LAN';
    case 'ISP':
      return down
        ? 'Down: no answer from your ISP'
        : "Slow: your ISP's connection";
    case 'Internet':
      return down
        ? 'Down: no answer from the internet'
        : health.hops.find((h) => h.kind === 'ISP')?.status === 'None'
        ? 'Slow: beyond your router'
        : 'Slow: beyond your ISP';
    case 'DNS':
      return down
        ? 'DNS down: names are not found'
        : 'Slow: DNS (looking up names)';
  }
  return health.status === 'None' ? 'Not measured yet' : 'Normal';
}

// Quasar's color for a status
export function statusColor(s: HealthStatus | undefined): string {
  switch (s) {
    case 'Normal':
      return 'positive';
    case 'Slow':
      return 'warning';
    case 'Bad':
    case 'Down':
      return 'negative';
    default:
      return 'grey';
  }
}
