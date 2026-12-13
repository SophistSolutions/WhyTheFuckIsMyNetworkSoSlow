<script setup lang="ts">
const props = defineProps({
  link: { type: String, required: false, default: undefined },
});
</script>

<template>
  <q-btn flat round dense :href="props.link" target="_blank"
    ><q-tooltip>View more details in new page</q-tooltip>
    <img src="images/as-new-page-link.png" width="19" />
  </q-btn>
</template>
