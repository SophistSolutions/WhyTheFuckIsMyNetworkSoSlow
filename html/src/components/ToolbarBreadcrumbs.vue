<script setup lang="ts">
import { PropType, ref, Ref, ToRef, toRef, watch } from "vue";

import { IBreadcrumb } from "src/router/RouteMeta";

const props = defineProps({
  breadcrumbs: { type: Array as PropType<IBreadcrumb[]>, required: true },
});

// Based on code I had for Search.vue - not super logical - need to cleanup/better understand vue3 reactivity... LGP 2022-11-25
var breadcrumbsRO: ToRef<IBreadcrumb[]> = toRef(props, "breadcrumbs"); // read-only reference to the prop, so we are notified if it changes
let breadcrumbs: Ref<IBreadcrumb[]> = ref(props.breadcrumbs || []); // writable prop, we can update with v-model

watch(breadcrumbsRO, () => {
  breadcrumbs.value = props.breadcrumbs || [];
});
</script>

<template>
  <q-breadcrumbs separator=">" active-color="secondary">
    <template v-for="(item, index) in breadcrumbs" :key="index">
      <q-breadcrumbs-el
        :href="item.href"
        :disabled="item.disabled"
        :label="item.text"
        class="breadcrumbElt"
      />
    </template>
  </q-breadcrumbs>
</template>

<style scoped lang="scss">
.breadcrumbElt {
  text-transform: uppercase;
}
</style>
