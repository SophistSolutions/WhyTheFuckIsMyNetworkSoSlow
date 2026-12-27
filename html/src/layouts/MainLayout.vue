<script setup lang="ts">
import { ref, onMounted, watch } from "vue";

import { useQuasar } from "quasar";
import { useRoute, useRouter } from "vue-router";

import EssentialLink from "components/EssentialLink.vue";
import ServerContactWarning from "components/ServerContactWarning.vue";
import ToolbarBreadcrumbs from "components/ToolbarBreadcrumbs.vue";
import { IBreadcrumb, IContextMenuItem } from "src/router/RouteMeta";
import { useViewOptions } from "src/utils/ViewOptions";

const $q = useQuasar();
const route = useRoute();
const router = useRouter();

// Leave around stuff from sample layout, for a bit...
const linksList = [
  {
    title: "Home",
    caption: "Overview",
    icon: "home",
    link: "/#/",
  },
  {
    title: "About",
    caption: "About this application",
    icon: "api",
    link: "/#/about",
  },
  {
    title: "Devices",
    caption: "All devices (or filter)",
    icon: "devices",
    link: "/#/devices",
  },
  {
    title: "Networks",
    caption: "All networks (or filter)",
    icon: "wifi",
    link: "/#/networks",
  },
  {
    title: "Measurements",
    caption: "Round-trip times and loss",
    icon: "show_chart",
    link: "/#/measurements",
  },
  {
    title: "Settings",
    caption: "What WTF measures, and how",
    icon: "settings",
    link: "/#/settings",
  },
];

// The left panel opens as it was last left, in a wide window only: at or below q-drawer's breakpoint (its default,
// 1023px) it covers the page, and closes at each move to another page - so it starts closed there, and opening or
// closing it there is not remembered
const kDrawerBreakpoint_ = 1023;
const layoutUserOptions = useViewOptions("Main-Layout-User-Options", {
  LeftDrawerOpen: false,
});
const leftDrawerOpen = ref(
  layoutUserOptions.value.LeftDrawerOpen && $q.screen.width > kDrawerBreakpoint_
);
watch(leftDrawerOpen, (open) => {
  if ($q.screen.width > kDrawerBreakpoint_) {
    layoutUserOptions.value.LeftDrawerOpen = open;
  }
});

function toggleLeftDrawer() {
  leftDrawerOpen.value = !leftDrawerOpen.value;
}

const defaultContextMenu: IContextMenuItem[] = [
  { name: "No special operations on this page", enabled: false },
];
var breadcrumbs = ref<IBreadcrumb[]>([]);
var contextMenu = ref<IContextMenuItem[]>(defaultContextMenu);

function updateBreadcrumbs(newBreadCrumbs: IBreadcrumb[]) {
  // explicit EVENTs can be used to update the breadcrumbs (like when they contain dynamic per page information)
  breadcrumbs.value = newBreadCrumbs;
}

function updateContextMenu(newContextMenu: IContextMenuItem[]) {
  contextMenu.value = newContextMenu;
}

router.afterEach((to, from) => {
  // each time we nagivate, update the breadcrumbs
  breadcrumbs.value = to.meta.breadcrumbs ?? [];
  contextMenu.value = to.meta.contextMenu ?? defaultContextMenu;
});

onMounted(() => {
  // needed to capture the initial breadcrumbs value
  breadcrumbs.value = route.meta.breadcrumbs ?? [];
  contextMenu.value = route.meta.contextMenu ?? defaultContextMenu;
});
</script>

<template>
  <q-layout view="lHh Lpr lFf">
    <q-header elevated>
      <q-toolbar class="justify-between">
        <q-btn flat dense round icon="menu" aria-label="Menu" @click="toggleLeftDrawer" />
        <!-- a phone has room for one of the two: where you are -->
        <q-toolbar-title class="gt-xs"> WhyTheFuckIsMyNetworkSoSlow </q-toolbar-title>
        <ToolbarBreadcrumbs class="crumbs" v-model:breadcrumbs="breadcrumbs" />
        <!-- a page's own controls in this bar: the button that shows its options (CHILD_HEADER_SECTION) -->
        <div class="row no-wrap items-center q-ml-lg" id="HEADER_BAR_PAGE_SECTION" />
        <q-btn
          flat
          dense
          round
          icon="mdi-dots-vertical"
          class="pageMenuButton"
          aria-label="Menu"
          color="white"
        >
          <q-menu>
            <q-list style="min-width: 100px">
              <template v-for="(item, index) in contextMenu" :key="index">
                <q-item
                  v-if="item.name"
                  clickable
                  v-close-popup
                  :active="item.enabled"
                  :onClick="item.onClick"
                >
                  <q-item-section> {{ item.name }}</q-item-section>
                </q-item>
                <q-separator v-if="item?.dividerAfter" />
              </template>
            </q-list>
          </q-menu>
        </q-btn>
      </q-toolbar>
      <ServerContactWarning />
      <div class="row" id="CHILD_HEADER_SECTION" />
    </q-header>

    <q-drawer v-model="leftDrawerOpen" bordered>
      <q-list>
        <q-item-label header>WTF Objects</q-item-label>
        <EssentialLink v-for="link in linksList" :key="link.title" v-bind="link" />
      </q-list>
    </q-drawer>

    <q-page-container>
      <router-view
        @update:breadcrumbs="updateBreadcrumbs"
        @update:contextMenu="updateContextMenu"
      />
    </q-page-container>
  </q-layout>
</template>

<style scoped lang="scss">
.pageMenuButton {
  margin-left: 1in;
}

@media (max-width: 599px) {
  .crumbs {
    flex: 1;
    margin-left: 8px;
  }
  .pageMenuButton {
    margin-left: 0;
  }
}
</style>
