import { RemovableRef, useStorage } from '@vueuse/core';

/**
 *  How a page was last viewed - the left panel open or closed, a list's columns, sort and filters - kept in this
 *  browser's localStorage, under key. So each browser keeps its own, for each WTF it opens (localStorage is per origin:
 *  host and port), and none of it reaches WTF's database.
 *
 *  A field added to defaults later is filled in for options stored before it (mergeDefaults merges top-level fields
 *  only, so keep options flat). Open tabs do not follow each other's changes (listenToStorageChanges false): each keeps
 *  its own view, and a page opened next starts from whichever changed last.
 */
export function useViewOptions<T extends object>(
  key: string,
  defaults: T
): RemovableRef<T> {
  return useStorage<T>(key, defaults, localStorage, {
    mergeDefaults: true,
    listenToStorageChanges: false,
  });
}
