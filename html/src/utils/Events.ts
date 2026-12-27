/**
 *  What the user says happened, and when: one list for the whole page, so an event just added is marked on each of its
 *  strips at once (EventMarks). And whether the box to add or change one is open (EventBox), as much on the page can open it.
 */
import { DateTime } from 'luxon';
import { shallowRef } from 'vue';

import { IEvent } from 'src/models/IEvent';
import { fetchEvents } from 'src/proxy/API';

const events = shallowRef<IEvent[]>([]); // oldest first

export async function refreshEvents() {
  try {
    events.value = await fetchEvents();
  } catch {
    // logged; those read before stay
  }
}

// Those about this network, or about all of them
export function eventsOf(networkID: string | undefined): IEvent[] {
  return events.value.filter(
    (e) => e.network === undefined || e.network === networkID
  );
}

// "Sat, Dec 26, 5:40 PM"
export function eventTimeText(e: IEvent): string {
  return DateTime.fromISO(e.when).toLocaleString({
    weekday: 'short',
    month: 'short',
    day: 'numeric',
    hour: 'numeric',
    minute: '2-digit',
  });
}

// None while the box is closed. event: the one to change - none to add one
export const eventBox = shallowRef<{ event?: IEvent }>();
export function openEventBox(event?: IEvent) {
  eventBox.value = { event };
}
export function closeEventBox() {
  eventBox.value = undefined;
}
