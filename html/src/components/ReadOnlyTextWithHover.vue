<script setup lang="ts">
import { computed } from 'vue';

const props = defineProps({
  message: { type: String, required: true },
  link: { type: String, required: false, default: null },
  popupTitle: { type: String, required: false, default: null },
});

// on hover: popupTitle, or else the message itself (whole, where its column cuts it short)
const tooltip = computed(() => props.popupTitle ?? props.message);
</script>

<template>
  <span>
    <span v-if="!link"
      >{{ message }}<q-tooltip v-if="tooltip">{{ tooltip }}</q-tooltip></span
    >
    <a v-if="link" :href="link"
      >{{ message }}<q-tooltip v-if="tooltip">{{ tooltip }}</q-tooltip></a
    >
  </span>
</template>
