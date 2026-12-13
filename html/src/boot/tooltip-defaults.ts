import { boot } from 'quasar/wrappers';
import { QTooltip } from 'quasar';

/*
 *  Every tooltip waits kShowDelayMs_ after the mouse arrives before it shows, as the browser's own (title) tooltips do:
 *  so moving the mouse across a page - a table's cells - pops up nothing. Quasar's QTooltip shows at once (delay 0) by
 *  default, and has no app-wide setting, so this changes that prop's default - before any tooltip is made, which is
 *  when Vue reads it. A <q-tooltip :delay="..."> still sets its own.
 */
const kShowDelayMs_ = 1000;

interface PropsWithDelay_ {
  props?: { delay?: { default: number } };
}

export default boot(() => {
  const delayProp = (QTooltip as unknown as PropsWithDelay_).props?.delay;
  if (delayProp === undefined) {
    console.warn('QTooltip has no delay prop: tooltips show at once');
    return;
  }
  delayProp.default = kShowDelayMs_;
});
