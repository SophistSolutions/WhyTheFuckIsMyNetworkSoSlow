/**
 *  The icons this UI uses, by the names it uses: Material Design Icons' (mdi-...), and Material Icons'. Each is drawn as SVG,
 *  from the paths below, so the build has only these. The icon fonts have thousands, and a browser that does not trust WTF's
 *  own certificate caches nothing: it would download half a megabyte of them each time WTF is opened.
 *
 *  An icon not here is not drawn - its name shows instead, and the console says so: add it.
 */
import { boot } from 'quasar/wrappers';
import {
  matApi,
  matCancel,
  matCheckCircle,
  matChevronLeft,
  matChevronRight,
  matCircle,
  matClose,
  matComputer,
  matDelete,
  matDevices,
  matEdit,
  matHelpOutline,
  matHome,
  matMenu,
  matSettings,
  matShowChart,
  matWifi,
} from '@quasar/extras/material-icons';
import {
  mdiAlertOutline,
  mdiApplicationCogOutline,
  mdiCheck,
  mdiCheckboxBlankOutline,
  mdiChevronDown,
  mdiChevronUp,
  mdiClose,
  mdiCloseBox,
  mdiCubeOutline,
  mdiDatabaseOutline,
  mdiDevices,
  mdiDotsVertical,
  mdiEyeOutline,
  mdiInformationOutline,
  mdiLan,
  mdiMagnify,
  mdiMinusBox,
  mdiPin,
  mdiPinOutline,
  mdiSwapVertical,
  mdiTimerOutline,
  mdiTune,
  mdiWeb,
} from '@quasar/extras/mdi-v7';

const kIcons_: Record<string, string> = {
  api: matApi,
  cancel: matCancel,
  check_circle: matCheckCircle,
  chevron_left: matChevronLeft,
  chevron_right: matChevronRight,
  circle: matCircle,
  close: matClose,
  computer: matComputer,
  delete: matDelete,
  devices: matDevices,
  edit: matEdit,
  help_outline: matHelpOutline,
  home: matHome,
  menu: matMenu,
  settings: matSettings,
  show_chart: matShowChart,
  wifi: matWifi,
  'mdi-alert-outline': mdiAlertOutline,
  'mdi-application-cog-outline': mdiApplicationCogOutline,
  'mdi-check': mdiCheck,
  'mdi-checkbox-blank-outline': mdiCheckboxBlankOutline,
  'mdi-chevron-down': mdiChevronDown,
  'mdi-chevron-up': mdiChevronUp,
  'mdi-close': mdiClose,
  'mdi-close-box': mdiCloseBox,
  'mdi-cube-outline': mdiCubeOutline,
  'mdi-database-outline': mdiDatabaseOutline,
  'mdi-devices': mdiDevices,
  'mdi-dots-vertical': mdiDotsVertical,
  'mdi-eye-outline': mdiEyeOutline,
  'mdi-information-outline': mdiInformationOutline,
  'mdi-lan': mdiLan,
  'mdi-magnify': mdiMagnify,
  'mdi-minus-box': mdiMinusBox,
  'mdi-pin': mdiPin,
  'mdi-pin-outline': mdiPinOutline,
  'mdi-swap-vertical': mdiSwapVertical,
  'mdi-timer-outline': mdiTimerOutline,
  'mdi-tune': mdiTune,
  'mdi-web': mdiWeb,
};

export default boot(({ app }) => {
  app.config.globalProperties.$q.iconMapFn = (name: string) => {
    const icon = kIcons_[name];
    if (icon !== undefined) {
      return { icon };
    }
    if (!/^[Mm]\s?[-+]?\.?\d/.test(name)) {
      console.error(`No icon '${name}': add it to boot/icons.ts`); // not an SVG path either, as Quasar's own are
    }
    return undefined;
  };
});
