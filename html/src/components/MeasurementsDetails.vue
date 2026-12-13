<script setup lang="ts">
/**
 *  The measurements at one time, as a table under the chart the time was picked on: a row per series, its values as
 *  text, one per column after the first. Closed with its button (emits close).
 */
defineProps<{
  title: string;
  columns: string[];
  rows: { id: string; name: string; detail: string; cells: string[] }[];
}>();
defineEmits<{ close: [] }>();
</script>

<template>
  <div class="details">
    <div class="row items-center">
      <div class="text-subtitle2">{{ title }}</div>
      <q-space />
      <q-btn
        flat
        round
        dense
        size="sm"
        icon="mdi-close"
        aria-label="Close"
        @click="$emit('close')"
        ><q-tooltip>Close</q-tooltip></q-btn
      >
    </div>
    <q-markup-table flat dense separator="horizontal">
      <thead>
        <tr>
          <th class="text-left">{{ columns[0] }}</th>
          <th v-for="c in columns.slice(1)" :key="c" class="text-right">
            {{ c }}
          </th>
        </tr>
      </thead>
      <tbody>
        <tr v-for="r in rows" :key="r.id">
          <td class="text-left">
            <div>{{ r.name }}</div>
            <div class="caption">{{ r.detail }}</div>
          </td>
          <td v-for="(c, i) in r.cells" :key="i" class="text-right">
            {{ c }}
          </td>
        </tr>
      </tbody>
    </q-markup-table>
  </div>
</template>

<style lang="scss" scoped>
.details {
  border-top: 1px solid $grey-3;
  margin-top: 0.4em;
  padding-top: 0.4em;
}

.caption {
  color: $grey-7;
  font-size: 0.85rem;
}
</style>
