<script setup lang="ts">
import { computed } from 'vue';

import { TimeText } from 'src/utils/Linguistics';
import { useOutOfDate } from 'src/utils/ServerContact';

// Shown only while what the page shows is out of date - WTF has stopped answering - so the page is not taken for current
const outOfDate = useOutOfDate();
const text = computed((): string | undefined => {
  const o = outOfDate.value;
  if (o === undefined) {
    return undefined;
  }
  return o.since === undefined
    ? `Not updated: ${o.why}`
    : `Not updated since ${TimeText(o.since)}: ${
        o.why
      } - this page shows what it said then`;
});
</script>

<template>
  <div
    v-if="text"
    class="server-contact-warning row no-wrap items-center q-px-md q-py-xs bg-amber-3 text-black text-body2"
    role="status"
  >
    <q-icon name="mdi-alert-outline" size="xs" class="q-mr-sm" />
    {{ text }}
  </div>
</template>
