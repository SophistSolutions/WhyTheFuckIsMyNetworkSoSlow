<script setup lang="ts">
/**
 *  The box to add an event, or to change or remove one. One is on each page that shows events, and openEventBox opens it.
 */
import { DateTime } from 'luxon';
import { computed, onUnmounted, ref, watch } from 'vue';

import { IEvent } from 'src/models/IEvent';
import { INetwork } from 'src/models/network/INetwork';
import { GetNetworkName } from 'src/models/network/Utils';
import { deleteEvent, storeEvent } from 'src/proxy/API';
import { closeEventBox, eventBox, refreshEvents } from 'src/utils/Events';

const props = defineProps<{
  networks: INetwork[]; // those the page shows: only where there are several does the box ask which it is about
}>();

const changed = ref<IEvent>(); // none: it adds one
const text = ref('');
const when = ref(''); // the browser's local time, as its own input for one has it
const network = ref<string | null>(null); // null: all of them
const learnUsualAgain = ref(false);
const problem = ref<string>();
const busy = ref(false);

watch(eventBox, (box) => {
  if (box === undefined) {
    return;
  }
  const e = box.event;
  changed.value = e;
  text.value = e?.text ?? '';
  when.value = (e ? DateTime.fromISO(e.when) : DateTime.now()).toFormat(
    "yyyy-MM-dd'T'HH:mm"
  );
  network.value =
    (e || props.networks.length !== 1 ? e?.network : props.networks[0].id) ??
    null;
  learnUsualAgain.value = e?.learnUsualAgain ?? false;
  problem.value = undefined;
});
onUnmounted(closeEventBox);

const networkOptions = computed(() => [
  { label: 'All of them', value: null },
  ...props.networks.map((n) => ({ label: GetNetworkName(n), value: n.id })),
]);

// Closes the box once WTF has done as asked, or says in it why it did not
async function finish_(asked: Promise<void>) {
  busy.value = true;
  try {
    await asked;
    await refreshEvents();
    closeEventBox();
  } catch (e) {
    problem.value = e instanceof Error ? e.message : String(e);
  } finally {
    busy.value = false;
  }
}
function save() {
  void finish_(
    storeEvent({
      id: changed.value?.id,
      when: new Date(when.value).toISOString(),
      text: text.value,
      network: network.value ?? undefined,
      learnUsualAgain: learnUsualAgain.value,
    })
  );
}
</script>

<template>
  <q-dialog
    :modelValue="eventBox !== undefined"
    @update:modelValue="closeEventBox"
  >
    <q-card class="box">
      <q-form @submit="save">
        <q-card-section class="text-h6 q-pb-none">{{
          changed ? 'Change event' : 'Add event'
        }}</q-card-section>
        <q-card-section>
          <q-input
            v-model="text"
            outlined
            autofocus
            label="What happened"
            maxlength="500"
            class="q-mb-md"
          />
          <q-input
            v-model="when"
            outlined
            type="datetime-local"
            label="When"
            stack-label
          />
          <q-select
            v-if="networks.length > 1"
            v-model="network"
            outlined
            :options="networkOptions"
            label="Which network"
            emit-value
            map-options
            class="q-mt-md"
          />
          <div class="row items-center no-wrap q-mt-sm">
            <q-checkbox
              v-model="learnUsualAgain"
              dense
              label="Learn what is usual again from then"
            />
            <span class="q-ml-sm">
              <q-icon name="mdi-information-outline" class="text-grey-7" />
              <q-tooltip max-width="26em"
                >WTF judges your network by what is usual there: how fast it is
                in its best hours of the last two weeks. Check this if the event
                changed that for good, e.g. a new router: then only what is
                measured after it counts. WTF needs a day to learn it, as when
                it was new. The time before the event is still judged by what
                was usual then.</q-tooltip
              >
            </span>
          </div>
          <div v-if="problem" class="text-negative q-mt-md">{{ problem }}</div>
        </q-card-section>
        <q-card-actions class="q-px-md q-pb-md">
          <q-btn
            v-if="changed?.id"
            flat
            no-caps
            color="negative"
            label="Remove"
            :disable="busy"
            @click="finish_(deleteEvent(changed.id))"
          />
          <q-space />
          <q-btn v-close-popup flat no-caps color="primary" label="Cancel" />
          <q-btn
            type="submit"
            unelevated
            no-caps
            color="primary"
            :label="changed ? 'Save' : 'Add'"
            :disable="busy || !text.trim() || !when"
          />
        </q-card-actions>
      </q-form>
    </q-card>
  </q-dialog>
</template>

<style scoped>
.box {
  width: 440px;
}
</style>
