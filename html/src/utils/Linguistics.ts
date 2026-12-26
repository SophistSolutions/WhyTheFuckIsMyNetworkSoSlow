/*
 *  Return an array of image-url/label pairs, for the given array of device types.
 */
export function PluralizeNoun(t: string, n: number): string {
  let result = t;
  if (n == 0 || n > 1) {
    result += t.endsWith('s') ? 'es' : 's';
  }
  return result;
}

/*
 *  A time as a person reads it: the hour and minute if it is today, else with the day too.
 */
export function TimeText(d: Date): string {
  return d.toDateString() === new Date().toDateString()
    ? d.toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' })
    : d.toLocaleString([], {
        month: 'short',
        day: 'numeric',
        hour: '2-digit',
        minute: '2-digit',
      });
}

// A time of the clock, for a scale: "3 PM", or "3:15 PM" where it is not a whole hour. t: ms since the epoch
export function clockText(t: number): string {
  const at = new Date(t);
  return at.toLocaleTimeString(
    [],
    at.getMinutes() === 0
      ? { hour: 'numeric' }
      : { hour: 'numeric', minute: '2-digit' }
  );
}
