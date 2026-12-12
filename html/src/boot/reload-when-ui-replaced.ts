import { boot } from 'quasar/wrappers';

/*
 *  A page left open while WTF's UI is rebuilt or upgraded still runs the old UI, which loads its parts (each page, the
 *  charts) when first needed, by file names the new UI no longer has. So such a load fails, and the page with it - Vite
 *  reports it as vite:preloadError. Then reload, into the page being opened, if it was a page: the new UI loads.
 *
 *  At most once in kMinSecondsBetween_, so a part missing from the UI as installed shows its error, not a reload loop.
 */
const kReloadedAtKey_ = 'WTF-Reloaded-For-Replaced-UI-At'; // sessionStorage
const kMinSecondsBetween_ = 10;

export default boot(({ router }) => {
  let opening: string | undefined; // the page being opened when a part failed to load
  router.onError((_error, to) => {
    opening = router.resolve(to).href;
  });
  window.addEventListener('vite:preloadError', () => {
    // a timeout, so after the router has reported the navigation that failed (onError), if it was one
    setTimeout(() => {
      const last = Number(sessionStorage.getItem(kReloadedAtKey_) ?? 0);
      if (Date.now() - last < kMinSecondsBetween_ * 1000) {
        return;
      }
      sessionStorage.setItem(kReloadedAtKey_, String(Date.now()));
      if (opening !== undefined) {
        history.replaceState(history.state, '', opening);
      }
      window.location.reload();
    });
  });
});
