import { boot } from 'quasar/wrappers';

import { kCompileTimeConfiguration } from '../config/config';
import { Logger } from '../utils/Logger';

export default boot(async ({ router }) => {
  // the code of the page being opened: it can come while config.json does
  router
    .resolve(window.location.hash.slice(1) || '/')
    .matched.flatMap((r) => Object.values(r.components ?? {}))
    .forEach((c) => typeof c === 'function' && void (c as () => unknown)());

  let API_ROOT: string | null = null;
  let successfullyLoadedCFGFile = false;
  let cfgObj: any = null;
  try {
    const r = await fetch('/config.json');
    if (r.ok) {
      const contentType: string | null = r.headers.get('content-type');
      if (contentType && contentType.indexOf('application/json') !== -1) {
        cfgObj = await r.json();
        if (
          cfgObj &&
          cfgObj['API_ROOT'] &&
          typeof cfgObj['API_ROOT'] === 'string'
        ) {
          API_ROOT = cfgObj['API_ROOT'];
        }
        successfullyLoadedCFGFile = true;
      }
    }
  } catch (e) {
    Logger.warn(e);
  }
  if (successfullyLoadedCFGFile) {
    console.log(`Successfully loaded /config.json: ${JSON.stringify(cfgObj)}`);
  } else {
    console.log('No /config.json so using kCompileTimeConfiguration');
  }
  if (!API_ROOT) {
    API_ROOT = kCompileTimeConfiguration.APP_ROOT_API;
  }
  if (!API_ROOT) {
    // WTF serves the API and /config.json on the same ports, http and https: so the API is wherever that came from. Without it - this
    // page came from quasar's dev server, not from WTF - guess the port.
    API_ROOT = successfullyLoadedCFGFile
      ? window.location.origin
      : window.location.protocol +
        '//' +
        window.location.hostname +
        ':' +
        (kCompileTimeConfiguration.APP_DEFAULT_API_PORT ?? '80');
  }
  gRuntimeConfiguration = {
    API_ROOT: API_ROOT ?? '',
  };
  console.log(
    `gRuntimeConfiguration: ${JSON.stringify(gRuntimeConfiguration)}`
  );
});

/*
 *  Configuration object known at runtime.
 *  The app should access its runtime specified configuration (mainly pointer to API-Server but could be other stuff communicated to app at startup, like
 *  debug flags etc?).
 */
export let gRuntimeConfiguration = {
  API_ROOT: '' as string,
};
