<script setup lang="ts">
/**
 *  Text about the machine WTF runs on, the one that measures: each {host} in it is that machine's name, linked to its page. Not "this
 *  machine", which could be the one the reader browses from. Until its name is known (or if it cannot be), it is described instead.
 */
import { computed } from 'vue';

const props = defineProps<{
  text: string;
  host?: { id: string; name: string }; // fetchHost's
}>();
const parts = computed(() => props.text.split('{host}'));
const kNoName_ = 'the machine WTF runs on';
function described_(atStart: boolean): string {
  return atStart
    ? kNoName_.charAt(0).toUpperCase() + kNoName_.slice(1)
    : kNoName_;
}
</script>

<template>
  <span
    ><template v-for="(part, i) in parts" :key="i"
      ><template v-if="i > 0"
        ><router-link v-if="host" :to="`/device/${host.id}`">{{
          host.name
        }}</router-link
        ><template v-else>{{
          described_(i === 1 && parts[0] === '')
        }}</template></template
      >{{ part }}</template
    ></span
  >
</template>
