/**
 *  How a network is doing, and was over the last 24 hours, in words, for the home page: the sentence that answers its
 *  title, the big badge, and a few words on the day of each of the two layers.
 *
 *  It counts the blocks the strips draw (layerBlocks), so the words agree with what is drawn. What has no short wording
 *  that is true is left out: the strips show it.
 */
import { HealthStatus, INetworkHealth } from 'src/models/IMeasurements';
import {
  IPastBlock,
  inTrouble,
  layersOf,
  statusesOf,
  stillLearning,
} from 'src/utils/Health';
import { INetworkParts, LayerName, deviceItems } from 'src/utils/NetworkParts';

// What can be in trouble in each layer, and what a person would call it: to start a sentence, and on the badge
const kBaseParts_ = {
  wired: { name: 'Your wired network', short: 'Wired network' },
  router: { name: 'Your router', short: 'Router' },
  isp: { name: "Your ISP's connection", short: 'ISP' },
  internet: { name: 'Your internet connection', short: 'Internet' },
  wayOut: { name: 'Your internet', short: 'Internet' }, // either of those two, when it does not answer
  dns: { name: 'DNS (looking up names)', short: 'DNS' },
};
const kWiFiParts_ = {
  wifi: { name: 'Your Wi-Fi', short: 'Wi-Fi' },
  wifiOrRouter: { name: 'Your Wi-Fi or router', short: 'Wi-Fi or router' }, // a machine on Wi-Fi alone cannot tell which
  accessPoint: { name: 'An access point', short: 'Access point' }, // one that does not answer: a slow one is slow Wi-Fi
};
const kParts_ = { ...kBaseParts_, ...kWiFiParts_ };
type Part_ = keyof typeof kParts_;

function layerOf_(part: Part_): LayerName {
  return part in kWiFiParts_ ? 'wifi' : 'base';
}
function wordOf_(status: HealthStatus): string {
  return status === 'Down' ? 'down' : 'slow';
}

// A part in trouble at one time
interface ITrouble_ {
  part: Part_;
  status: HealthStatus; // Slow, Bad or Down
  detail?: string;
}

/*
 *  All in trouble at one time.
 *
 *  On the way out, the part to blame is the one nearest this machine (troubleAt), as all past it looks slow too. The Wi-Fi
 *  rests on the wired network and the router: while they are in trouble, the devices on it are slow to answer too, which is
 *  no trouble of its own. The ISP and all past it are not on the way to those devices, and explain none of theirs.
 */
function troublesOf_(
  health: INetworkHealth,
  parts: INetworkParts
): ITrouble_[] {
  const { status, troubleAt } = health;
  const { own } = parts;
  const layers = layersOf(
    health,
    own,
    (h) => parts.knownLayer(h.targets?.[0] ?? ''),
    (h) => parts.pingsSay(h.targets?.[0] ?? '')
  );
  const isDown = status === 'Down';
  const result: ITrouble_[] = [];
  if (troubleAt === 'DNS') {
    result.push({ part: 'dns', status });
  } else if (troubleAt === 'Internet') {
    result.push({ part: isDown ? 'wayOut' : 'internet', status });
  } else if (troubleAt === 'ISP') {
    const detail = isDown ? 'no answer from your ISP' : undefined;
    result.push({ part: isDown ? 'wayOut' : 'isp', status, detail });
  }

  const atRouter = troubleAt === 'Gateway';
  const wired = layers.Wired.status;
  const wifi = statusesOf(health, layers, own).wifi;
  const silent = layers.AccessPoints.devices.filter((d) => d.status === 'Down');
  if (atRouter && !own.wired) {
    result.push({ part: 'wifiOrRouter', status });
  } else if (atRouter && (isDown || !inTrouble(wired))) {
    result.push({ part: 'router', status });
  } else if (own.wired && inTrouble(wired)) {
    result.push({ part: 'wired', status: wired });
  } else if (silent.length > 0) {
    const targets = silent.map((d) => d.targets?.[0] ?? '');
    const names = deviceItems(targets, parts).map((d) => d.name);
    const detail = names.join(', ');
    result.push({ part: 'accessPoint', status: 'Down', detail });
  } else if (inTrouble(wifi)) {
    result.push({ part: own.wired ? 'wifi' : 'wifiOrRouter', status: wifi });
  }
  return result;
}

// A quarter of an hour
interface IMoment_ {
  status: Record<LayerName, HealthStatus>; // as the strips draw it
  troubles: ITrouble_[];
}
const kPerHour_ = 4;
const kLong_ = 2 * kPerHour_; // trouble in a layer for this long is news, even if it is fine now

function measuredIn_(moments: IMoment_[], layer: LayerName): number {
  return moments.filter((m) => m.status[layer] !== 'None').length;
}

// One trouble over the day. A part that was slow, and at other times down, had two.
interface ITroubleOfDay_ {
  part: Part_;
  word: string;
  count: number; // of its moments
  isLong: boolean; // counting any other in its layer too
  now?: ITrouble_;
}

// The main one first: in trouble now (the worst before the others), or else for long
function troublesOfDay_(moments: IMoment_[]): ITroubleOfDay_[] {
  const all = moments.flatMap((m) => m.troubles);
  const last = moments[moments.length - 1];
  // the time one access point was down is not another's
  const keyOf = ({ part, status, detail }: ITrouble_) =>
    part === 'accessPoint' ? detail : `${part} ${wordOf_(status)}`;
  const countIn = (layer: LayerName) =>
    moments.filter((m) => m.troubles.some((t) => layerOf_(t.part) === layer))
      .length;
  const badness = (t: ITroubleOfDay_) =>
    ['Slow', 'Bad', 'Down'].indexOf(t.now?.status ?? 'None');
  return [...new Set(all.map(keyOf))]
    .map((key) => {
      const its = all.filter((t) => keyOf(t) === key);
      const { part, status } = its[0];
      return {
        part,
        word: wordOf_(status),
        count: its.length,
        isLong: countIn(layerOf_(part)) >= kLong_,
        now: last.troubles.find((t) => keyOf(t) === key),
      };
    })
    .sort(
      (a, b) =>
        badness(b) - badness(a) ||
        Number(b.isLong) - Number(a.isLong) ||
        b.count - a.count
    );
}

// Lengths of time, given in moments
function hours_(moments: number): number {
  return Math.round(moments / kPerHour_);
}
function amount_(moments: number): string {
  return moments < kLong_
    ? `${moments * 15} minutes`
    : `${hours_(moments)} hours`;
}
function span_(measured: number): string {
  return hours_(measured) >= 24
    ? 'the last 24 hours'
    : `the ${amount_(measured)} measured`;
}
// e.g. "22 of the last 24 hours", "45 minutes of the 5 hours measured"
function share_(moments: number, measured: number): string {
  const part = moments < kLong_ ? amount_(moments) : hours_(moments);
  return `${part} of ${span_(measured)}`;
}

export interface ISentence {
  bold: string; // how it starts, if there is trouble to name first
  text: string;
}

function mainSentence_(t: ITroubleOfDay_, moments: IMoment_[]): ISentence {
  const { word, count, now } = t;
  const { name } = kParts_[t.part];
  const strip = moments.map((m) => m.status[layerOf_(t.part)]);
  const measured = measuredIn_(moments, layerOf_(t.part));
  const time = `for ${share_(count, measured)}`;
  if (now && (word === 'down' || count < kLong_)) {
    const detail = now.detail ? `: ${now.detail}` : '';
    return {
      bold: `${name} is ${word} right now${detail}.`,
      text: strip.slice(0, -1).some(inTrouble)
        ? `It has been ${word} ${time}.`
        : `It was fine for the rest of ${span_(measured)}.`,
    };
  }
  return {
    bold: word === 'down' ? `${name} was down.` : `${name} is the slow part.`,
    text: now
      ? `It is ${word} right now, and was ${time}.`
      : strip[strip.length - 1] === 'Normal'
      ? `It is fine right now, but was ${word} ${time}.`
      : `It was ${word} ${time}.`,
  };
}

function shortSentence_(t: ITroubleOfDay_, was: string, time: string): string {
  return `${kParts_[t.part].name} ${was} ${t.word} for ${time}.`;
}

// What was fine all through, e.g. "Your internet and wired network were fine" - of what was measured for hours at least
function fineText_(
  moments: IMoment_[],
  hours: number,
  health: INetworkHealth,
  parts: INetworkParts
): string {
  const isFine = (layer: LayerName, isBad: (m: IMoment_) => boolean) =>
    hours_(measuredIn_(moments, layer)) >= hours && !moments.some(isBad);
  const isLocal = (t: ITrouble_) => t.part === 'wired' || t.part === 'router';
  const names: string[] = [];
  // to the one using the internet, it is not fine while anything on the way to it is not
  if (
    isFine('base', (m) => inTrouble(m.status.base)) &&
    health.hops.some((h) => h.kind === 'Internet' && h.status === 'Normal')
  ) {
    names.push('internet');
  }
  if (parts.own.wired && isFine('base', (m) => m.troubles.some(isLocal))) {
    names.push('wired network');
  }
  if (isFine('wifi', (m) => inTrouble(m.status.wifi))) {
    names.push('Wi-Fi');
  }
  // a device not answering may be off or asleep, which is no trouble of the network's - but then not everything is fine
  const allAnswer = !health.watchedDevices?.some((h) => h.status === 'Down');
  if (allAnswer && names.length === (parts.own.wired ? 3 : 2)) {
    return 'Everything was fine';
  }
  const list = names.join(', ').replace(/, ([^,]*)$/, ' and $1');
  return list && `Your ${list} ${names.length > 1 ? 'were' : 'was'} fine`;
}

function sentence_(
  [main, ...others]: ITroubleOfDay_[],
  moments: IMoment_[],
  health: INetworkHealth,
  parts: INetworkParts
): ISentence {
  const measured = measuredIn_(moments, main ? layerOf_(main.part) : 'base');
  const hours = hours_(measured);
  const fine = fineText_(moments, hours, health, parts);
  if (main === undefined) {
    return { bold: '', text: fine && `${fine} for ${span_(measured)}.` };
  }
  const second = others
    .sort((a, b) => b.count - a.count)
    .find((t) => t.part !== main.part);
  const also =
    second && shortSentence_(second, 'was also', amount_(second.count));
  if (main.now || main.isLong) {
    const { bold, text } = mainSentence_(main, moments);
    const time = hours >= 24 ? 'all day' : 'all that time';
    const rest = also ?? (fine && `${fine} ${time}.`);
    return { bold, text: `${text} ${rest}`.trim() };
  }
  const { base, wifi } = moments[moments.length - 1].status;
  const start = base === 'Normal' && wifi === 'Normal' ? 'Fine now. ' : '';
  const time = share_(main.count, measured);
  const text = `${start}${shortSentence_(main, 'was', time)} ${also ?? ''}`;
  return { bold: '', text: text.trim() };
}

export interface IBadge {
  text: string;
  status: HealthStatus; // for its color
}

function badge_(health: INetworkHealth, main?: ITroubleOfDay_): IBadge {
  if (health.status === 'None') {
    return { text: 'Not measured yet', status: 'None' };
  }
  if (main && (main.now || main.isLong)) {
    const was = main.word === 'down' && !main.now ? 'was ' : '';
    return {
      text: `${kParts_[main.part].short} ${was}${main.word}`,
      status: main.now?.status ?? 'Slow',
    };
  }
  const text = stillLearning(health) ? 'Normal so far' : 'Normal';
  return { text, status: 'Normal' };
}

// A few words on a layer's day, as its strip shows it - none where the badge beside them, of now, says it all
function layerWords_(
  layer: LayerName,
  moments: IMoment_[],
  health: INetworkHealth
): string | undefined {
  const last = moments[moments.length - 1];
  const measured = measuredIn_(moments, layer);
  const isAccessPoint = (t: ITrouble_) => t.part === 'accessPoint';
  const bad = moments.filter((m) => inTrouble(m.status[layer]));
  if (last.status[layer] === 'None' || (bad.length === 1 && bad[0] === last)) {
    return undefined;
  }
  if (bad.length === 0) {
    const time = hours_(measured) >= 24 ? 'all day' : `for ${span_(measured)}`;
    return `fine ${stillLearning(health) ? 'so far' : time}`;
  }
  // with an access point down, the rest of the Wi-Fi is not, and may not be slow either
  const words = bad
    .filter((m) => layer === 'base' || !m.troubles.some(isAccessPoint))
    .map((m) => wordOf_(m.status[layer]));
  const down = words.filter((w) => w === 'down');
  const others = words.filter((w) => w !== 'down');
  const said = down.length > others.length ? down : others;
  const count = said.length;
  const time = count < kLong_ ? amount_(count) : share_(count, measured);
  return count > 0 ? `${said[0]} for ${time}` : undefined;
}

export interface IDayInWords {
  badge: IBadge; // of now and the day
  sentence?: ISentence; // none with under an hour known
  layers?: Record<LayerName, string | undefined>; // the same: a few words on the day of each
}

// blocks: the last 24 hours of each layer (layerBlocks), the last of them now. health: now's, and parts from it.
export function dayInWords(
  blocks: Record<LayerName, IPastBlock[]>,
  health: INetworkHealth,
  parts: INetworkParts
): IDayInWords {
  const moments = blocks.base.map((b, i) => ({
    status: { base: b.status, wifi: blocks.wifi[i].status },
    troubles: b.health ? troublesOf_(b.health, parts) : [],
  }));
  const troubles = troublesOfDay_(moments);
  const badge = badge_(health, troubles[0]);
  const known = moments.filter(
    (m) => m.status.base !== 'None' || m.status.wifi !== 'None'
  );
  if (health.status === 'None' || known.length <= kPerHour_) {
    return { badge };
  }
  return {
    badge,
    sentence: sentence_(troubles, moments, health, parts),
    layers: {
      base: layerWords_('base', moments, health),
      wifi: layerWords_('wifi', moments, health),
    },
  };
}
