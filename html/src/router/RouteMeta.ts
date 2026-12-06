/**
 *  What a route's meta (routes.ts) gives MainLayout's toolbar - its breadcrumbs and its ... menu - and a page can replace
 *  (its update:breadcrumbs and update:contextMenu events)
 */
export interface IBreadcrumb {
  text: string;
  href?: string;
  disabled?: boolean;
}

export interface IContextMenuItem {
  name: string;
  enabled: boolean;
  onClick?: () => void;
  dividerAfter?: boolean;
}

declare module 'vue-router' {
  interface RouteMeta {
    breadcrumbs?: IBreadcrumb[];
    contextMenu?: IContextMenuItem[];
  }
}
