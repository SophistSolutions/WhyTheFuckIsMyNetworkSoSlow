import { computed, ComputedRef, ref } from 'vue';
import { useNow } from '@vueuse/core';

/**
 *  Whether what the UI shows is current: proxy/API.ts reports each request it makes to WTF here, so the header can say
 *  when WTF stopped answering (ServerContactWarning.vue).
 *
 *  WTF answered a request when it sent a status below 500 - a 4xx (a device it no longer knows, say) is an answer. A
 *  5xx (503 while its database loads) is not, nor a request that failed with no answer, nor one still waiting after
 *  kSlowAnswerSeconds_: a phone off the network can wait minutes for a connection to time out.
 */

// a request still waiting this long counts as unanswered
const kSlowAnswerSeconds_ = 30;
// what the page shows is called out of date once WTF has not answered for this long: about 2 of the pages' 15-second polls
const kOutOfDateAfterSeconds_ = 30;

const lastAnsweredAt_ = ref<number>(); // Date.now () when WTF last answered; undefined till it first does
const failure_ = ref<string>(); // why the latest request started since then went unanswered
const waiting_ = new Map<number, number>(); // the requests waiting for an answer: token -> when each started
const oldestWaitingSince_ = ref<number>();
let nextToken_ = 0;

/**
 *  A request to WTF starts: pass the token it returns to requestEnded.
 */
export function requestStarted(): number {
  const token = ++nextToken_;
  waiting_.set(token, Date.now());
  oldestWaitingSince_.value = Math.min(...waiting_.values());
  return token;
}

/**
 *  A request to WTF ended: unanswered says why WTF did not answer it, undefined if it did.
 */
export function requestEnded(token: number, unanswered?: string) {
  const startedAt = waiting_.get(token) ?? 0;
  waiting_.delete(token);
  oldestWaitingSince_.value =
    waiting_.size === 0 ? undefined : Math.min(...waiting_.values());
  if (unanswered === undefined) {
    lastAnsweredAt_.value = Date.now();
    failure_.value = undefined;
  } else if (
    lastAnsweredAt_.value === undefined ||
    startedAt > lastAnsweredAt_.value
  ) {
    // a request started before WTF's last answer tells nothing newer than that answer
    failure_.value = unanswered;
  }
}

export interface IOutOfDate {
  since?: Date; ///< when WTF last answered: undefined if it has not answered since the page loaded
  why: string; ///< why not since, as a phrase: "no answer from WTF"
}

/**
 *  Whether what the page shows is out of date, checked each second: undefined while WTF answers.
 */
export function useOutOfDate(): ComputedRef<IOutOfDate | undefined> {
  const now = useNow({ interval: 1000 });
  return computed(() => {
    const t = now.value.getTime();
    const waitingLong =
      oldestWaitingSince_.value !== undefined &&
      t - oldestWaitingSince_.value > kSlowAnswerSeconds_ * 1000;
    if (failure_.value === undefined && !waitingLong) {
      return undefined;
    }
    const last = lastAnsweredAt_.value;
    if (last !== undefined && t - last < kOutOfDateAfterSeconds_ * 1000) {
      return undefined;
    }
    return {
      since: last === undefined ? undefined : new Date(last),
      why: failure_.value ?? 'no answer from WTF',
    };
  });
}
