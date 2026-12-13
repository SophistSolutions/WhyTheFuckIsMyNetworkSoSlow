<script setup lang="ts">
import { computed, onMounted, onUnmounted, ref, useSlots } from 'vue';

import ClearButton from 'src/components/ClearButton.vue';
import FilterSummaryMessage from 'src/components/FilterSummaryMessage.vue';

/*
 *  A page's options, in a panel below the header bar (MainLayout's CHILD_HEADER_SECTION), hidden till wanted: a button
 *  in the header bar shows them, and while a filter hides some of the items, "Filtered" beside it says so (and shows
 *  them too). Unless pinned, they hide again on a click on the page; pinned, they stay open, and the page opens with
 *  them.
 *
 *  Two slots, each a row of its own - what is listed apart from how it is shown:
 *    filters   what is listed: wraps onto more lines in a narrow window; the count listed, and the button that clears
 *              the filters, at its right
 *    shown     how the items are shown; the pin and hide buttons at its right
 */
const props = defineProps({
  pinned: { type: Boolean, required: true },
  filtered: { type: Boolean, default: false },
  nItemsSelected: { type: Number, default: 0 },
  nTotalItems: { type: Number, default: 0 },
  itemsName: { type: String, default: 'items' },
});
const emit = defineEmits(['update:pinned', 'clearFilter']);
const slots = useSlots();

const open = ref<boolean>(props.pinned);

// MainLayout's places for these are in the document only once the whole page is mounted
// (https://github.com/storybookjs/storybook/issues/17954)
const mounted = ref(false);

// Unpinned, they hide a few seconds after the mouse leaves them - the header, or a menu open from it (a select's
// menu is not in the header: Quasar puts it in the document's body) - or at once, on a click on the page
const kAutoHideSeconds_ = 4;
let mouseOverOptions_ = false;
let lastUsed_ = Date.now();
let autoHideTimer_: undefined | ReturnType<typeof setInterval>;
function inOptions_(e: Event): boolean {
  return (e.target as Element | null)?.closest('.q-header, .q-menu') != null;
}
function onPointerOver_(e: PointerEvent) {
  mouseOverOptions_ = inOptions_(e);
}
function onMouseOut_(e: MouseEvent) {
  if (e.relatedTarget == null) {
    mouseOverOptions_ = false; // out of the window
  }
}
function onKeyDown_(e: KeyboardEvent) {
  if (inOptions_(e)) {
    lastUsed_ = Date.now(); // typing a search, say
  }
}
function onClick_(e: MouseEvent) {
  if (
    open.value &&
    !props.pinned &&
    (e.target as Element | null)?.closest('.q-page-container')
  ) {
    open.value = false;
  }
}
function autoHide_() {
  if (!open.value || props.pinned) {
    return;
  }
  if (mouseOverOptions_ || document.querySelector('.q-menu') != null) {
    lastUsed_ = Date.now();
  } else if (Date.now() - lastUsed_ >= kAutoHideSeconds_ * 1000) {
    open.value = false;
  }
}
function setOpen_(o: boolean) {
  open.value = o;
  lastUsed_ = Date.now();
}
onMounted(() => {
  mounted.value = true;
  document.addEventListener('pointerover', onPointerOver_);
  document.addEventListener('mouseout', onMouseOut_);
  document.addEventListener('keydown', onKeyDown_);
  document.addEventListener('click', onClick_);
  autoHideTimer_ = setInterval(autoHide_, 500);
});
onUnmounted(() => {
  document.removeEventListener('pointerover', onPointerOver_);
  document.removeEventListener('mouseout', onMouseOut_);
  document.removeEventListener('keydown', onKeyDown_);
  document.removeEventListener('click', onClick_);
  clearInterval(autoHideTimer_);
});

const pinTitle = computed<string>(() =>
  props.pinned
    ? 'Pinned: these options stay open, here and when you come back.\nClick to unpin, so they hide by themselves.'
    : `Unpinned: these options hide by themselves, ${kAutoHideSeconds_} seconds after the mouse leaves them, or on a click on the page.\nClick to pin, so they stay open.`
);
</script>

<template>
  <Teleport to="#HEADER_BAR_PAGE_SECTION" v-if="mounted">
    <span v-if="filtered" class="filteredReminder" @click="setOpen_(true)"
      ><q-tooltip>{{
        `Filtered: showing ${nItemsSelected} of ${nTotalItems} ${itemsName}`
      }}</q-tooltip
      >Filtered</span
    >
    <q-btn
      flat
      dense
      round
      icon="mdi-tune"
      :class="{ optionsButtonOpen: open }"
      @click="setOpen_(!open)"
      ><q-tooltip>{{
        open ? 'Hide the options' : "This page's options"
      }}</q-tooltip></q-btn
    >
  </Teleport>
  <Teleport to="#CHILD_HEADER_SECTION" v-if="mounted">
    <!-- slides open and shut -->
    <q-slide-transition>
      <div v-show="open" class="optionsPanel">
        <q-toolbar v-if="slots.filters" class="secondary-toolbar filterToolbar">
          <slot name="filters" />
          <!-- at the right, on whichever line it lands -->
          <div
            class="row no-wrap items-center"
            style="gap: 1em; margin-left: auto"
          >
            <FilterSummaryMessage
              :filtered="filtered"
              :nItemsSelected="nItemsSelected"
              :nTotalItems="nTotalItems"
              :itemsName="itemsName"
            />
            <ClearButton v-if="filtered" @click="emit('clearFilter')" />
          </div>
        </q-toolbar>
        <q-toolbar class="secondary-toolbar">
          <div class="row no-wrap items-center" style="gap: 2em">
            <slot name="shown" />
          </div>
          <q-space />
          <q-btn
            flat
            dense
            round
            size="sm"
            :icon="pinned ? 'mdi-pin' : 'mdi-pin-outline'"
            @click="emit('update:pinned', !pinned)"
            ><q-tooltip>{{ pinTitle }}</q-tooltip></q-btn
          >
          <q-btn
            flat
            dense
            round
            size="sm"
            icon="mdi-chevron-up"
            @click="setOpen_(false)"
            ><q-tooltip>Hide the options</q-tooltip></q-btn
          >
        </q-toolbar>
      </div>
    </q-slide-transition>
  </Teleport>
</template>

<style lang="scss" scoped>
// Based on .q-layout__section--marginal
.secondary-toolbar {
  background-color: var(--q-primary);
  color: #fff;
}

// q-toolbar's own no-wrap class is overridden: both classes
.filterToolbar.q-toolbar {
  flex-wrap: wrap;
  gap: 0.4em 2em;
  padding-top: 4px;
  padding-bottom: 4px;
}

// a filter too wide for the line moves to the next, whole
.filterToolbar > :deep(*) {
  flex-shrink: 0;
  white-space: nowrap;
}

.filteredReminder {
  font-style: italic;
  color: #ffe082; // amber-2
  cursor: pointer;
  margin-right: 0.5em;
}

.filteredReminder:hover {
  text-decoration: underline;
}

.optionsPanel {
  width: 100%;
}

.optionsButtonOpen {
  background-color: rgba(255, 255, 255, 0.2);
}
</style>
