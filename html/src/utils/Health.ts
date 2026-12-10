/**
 *  How a network is doing now, from the last hour's probes (GET .../measurements/recent): each hop on the way out - the
 *  gateway, the ISP's first router, the public hosts - and a verdict naming the nearest hop that is not normal, which is
 *  where the trouble starts (every hop past it is slow too).
 *
 *  The limits are fixed first guesses, the same for every network - not yet each hop's own usual, from its past days.
 */
import { IMeasurementRecent, MeasurementKind } from 'src/models/IMeasurements';

export type HopKind = 'Gateway' | 'ISP' | 'Internet';
export type ProbedKind = HopKind | 'Device'; // a hop, or a device the user watches
export const kHops: HopKind[] = ['Gateway', 'ISP', 'Internet'];

export type HealthStatus = 'none' | 'normal' | 'slow' | 'bad' | 'down';

export interface IHopHealth {
  status: HealthStatus;
  targets: string[]; // what was probed
  roundTripMS?: number; // the median of the answered probes, in the window
  lossPercent?: number;
  bursts: { roundTripMS: number | null; lost: boolean }[]; // each burst of the last hour, oldest first: for a sparkline
}

// The window "now" is judged over: the last three bursts, at the default interval (5 minutes)
const kNowWindowMS_ = 15 * 60 * 1000;
// Probes further apart than this are in different bursts
const kBurstGapMS_ = 60 * 1000;
// First guesses: the round trip, ms, past which a hop is slow, then bad; and the loss, %
const kRoundTripLimitsMS_: Record<ProbedKind, [number, number]> = {
  Gateway: [10, 50],
  Device: [50, 200], // often on Wi-Fi, often asleep
  ISP: [30, 100],
  Internet: [60, 150],
};
const kLossLimitsPercent_: [number, number] = [10, 30];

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

function answered_(samples: ISample[]): number[] {
  return samples.flatMap((s) => (s.value === null ? [] : [s.value]));
}

// How a hop (or a watched device) is doing: its series in recent, judged over the window before now
export function hopHealth(
  recent: IMeasurementRecent[],
  hop: ProbedKind,
  now: number
): IHopHealth {
  const samples = samplesOf(recent, hop);
  const targets = [
    ...new Set(
      recent
        .filter((r) => r.series.kind === hop)
        .flatMap((r) => (r.series.target ? [r.series.target] : []))
    ),
  ];
  const bursts = groupByGaps(samples, kBurstGapMS_).map((b) => ({
    roundTripMS: median_(answered_(b)) ?? null,
    lost: b.some((s) => s.value === null),
  }));
  const inWindow = samples.filter((s) => now - s.t <= kNowWindowMS_);
  if (inWindow.length === 0) {
    return { status: 'none', targets, bursts };
  }
  const answered = answered_(inWindow);
  const roundTripMS = median_(answered);
  const lossPercent =
    ((inWindow.length - answered.length) * 100) / inWindow.length;
  const [slowMS, badMS] = kRoundTripLimitsMS_[hop];
  const [slowLoss, badLoss] = kLossLimitsPercent_;
  const status: HealthStatus =
    roundTripMS === undefined
      ? 'down'
      : roundTripMS > badMS || lossPercent >= badLoss
      ? 'bad'
      : roundTripMS > slowMS || lossPercent >= slowLoss
      ? 'slow'
      : 'normal';
  return { status, targets, roundTripMS, lossPercent, bursts };
}

export interface IVerdict {
  status: HealthStatus; // the worst hop's
  text: string;
}

// A hop's status as it bears on the traffic out: normal if a hop measured past it is - the traffic passes through it, so
// it is only slow to answer probes itself (a router answers one with a short TTL from its control plane: slowly, and at
// a limited rate)
export function effectiveStatus(
  hops: Record<HopKind, IHopHealth>,
  hop: HopKind
): HealthStatus {
  const status = hops[hop].status;
  const past = kHops.slice(kHops.indexOf(hop) + 1);
  return status !== 'none' && past.some((h) => hops[h].status === 'normal')
    ? 'normal'
    : status;
}

// The nearest hop not normal names where the trouble starts
export function verdict(hops: Record<HopKind, IHopHealth>): IVerdict {
  if (kHops.every((h) => hops[h].status === 'none')) {
    return { status: 'none', text: 'Not measured yet' };
  }
  const first = kHops.find(
    (h) =>
      effectiveStatus(hops, h) !== 'none' &&
      effectiveStatus(hops, h) !== 'normal'
  );
  if (first === undefined) {
    return { status: 'normal', text: 'Normal' };
  }
  const down = hops[first].status === 'down';
  switch (first) {
    case 'Gateway':
      return {
        status: hops[first].status,
        text: down
          ? 'Down: no answer from your router'
          : 'Slow: your Wi-Fi or LAN',
      };
    case 'ISP':
      return {
        status: hops[first].status,
        text: down
          ? 'Down: no answer from your ISP'
          : "Slow: your ISP's connection",
      };
    case 'Internet':
      return {
        status: hops[first].status,
        text: down
          ? 'Down: no answer from the internet'
          : hops.ISP.status === 'none'
          ? 'Slow: beyond your router'
          : 'Slow: beyond your ISP',
      };
  }
}

// Quasar's color for a status
export function statusColor(s: HealthStatus): string {
  switch (s) {
    case 'normal':
      return 'positive';
    case 'slow':
      return 'warning';
    case 'bad':
    case 'down':
      return 'negative';
    default:
      return 'grey';
  }
}
