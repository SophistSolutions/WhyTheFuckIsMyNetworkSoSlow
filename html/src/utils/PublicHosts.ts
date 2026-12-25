import { IMeasurementRecent } from 'src/models/IMeasurements';

/**
 *  The public hosts WTF prefers, and who runs each it may choose (Discovery/Measurements.cpp's kWellKnownHosts_)
 */
export const kDefaultPublicHosts = ['1.1.1.1', '8.8.8.8', '9.9.9.9'];

export const kPublicHostOperators: Record<string, string> = {
  '1.1.1.1': 'Cloudflare',
  '8.8.8.8': 'Google',
  '9.9.9.9': 'Quad9',
  '208.67.222.222': 'OpenDNS',
  '94.140.14.14': 'AdGuard',
  '76.76.2.0': 'Control D',
  '95.85.95.85': 'Gcore',
  '223.5.5.5': 'Alibaba',
  '119.29.29.29': 'DNSPod',
  '77.88.8.8': 'Yandex',
};

/**
 *  Those probed in the last burst of the samples given, the preferred first - undefined if there was none
 */
export function PublicHostsLastProbed(
  recent: IMeasurementRecent[]
): string[] | undefined {
  const ends = new Map<string, number>(); // when each was last probed, ms
  for (const r of recent) {
    const seconds = r.seconds[r.seconds.length - 1];
    if (
      r.series.kind === 'Internet' &&
      r.series.target !== undefined &&
      seconds !== undefined
    ) {
      const end = new Date(r.start).getTime() + seconds * 1000;
      ends.set(r.series.target, Math.max(end, ends.get(r.series.target) ?? 0));
    }
  }
  const last = Math.max(...ends.values());
  const kPreferred = Object.keys(kPublicHostOperators);
  const place = (h: string) =>
    kPreferred.includes(h) ? kPreferred.indexOf(h) : kPreferred.length;
  const kSameBurst = 60 * 1000;
  const result = [...ends]
    .filter(([, end]) => last - end < kSameBurst)
    .map(([h]) => h)
    .sort((a, b) => place(a) - place(b));
  return result.length > 0 ? result : undefined;
}

export const kDefaultPublicHostsIPv6 = [
  '2606:4700:4700::1111',
  '2001:4860:4860::8888',
  '2620:fe::fe',
];
