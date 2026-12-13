// Generated from the Vue SFC layout: one component per file, no build step needed.
import { computed, onBeforeUnmount, onMounted, ref, watch } from '../../res/vue.esm-browser.prod.js'
import { route, view, href, useRouter } from '../router.js'
import DropdownMenu from '../components/ui/DropdownMenu.js'
import BackToTop from '../components/ui/BackToTop.js'
import { useAuthStore } from '../stores/auth.js'
import { useNotify, errorMessage } from '../composables/useNotify.js'

export default {
  name: 'AdminLayout',
  components: { DropdownMenu, BackToTop },
  props: {},
  setup(props, { emit }) {
  const router = useRouter()
  const auth = useAuthStore()
  const notify = useNotify()
  const sidebarOpen = ref(false)

  const items = computed(() =>
    [
      { name: 'dashboard', label: 'Dashboard', icon: 'fa-dashboard' },
      { name: 'users', label: 'Users', icon: 'fa-user' },
      { name: 'online', label: 'Online Users', icon: 'fa-eye' },
      { name: 'profiles', label: 'Profiles', icon: 'fa-id-card' },
      { name: 'routers', label: 'Routers', icon: 'fa-server' },
      { name: 'traffic', label: 'Traffic', icon: 'fa-exchange' },
      { name: 'vpn', label: 'VPN', icon: 'fa-shield' },
      { name: 'cloud', label: 'Cloud', icon: 'fa-cloud' },
      { name: 'owners', label: 'Members', icon: 'fa-users', mainOnly: true },
      { name: 'settings', label: 'Settings', icon: 'fa-gear' },
    ].filter((i) => !i.mainOnly || auth.isMainOwner),
  )

  watch(() => route.fullPath, () => (sidebarOpen.value = false))

  // a click anywhere except the menu itself (or its toggle button) closes the sidebar
  function onDocClick(e) {
    if (!sidebarOpen.value) return
    if (e.target.closest('#sidebar') || e.target.closest('.navbar-toggler')) return
    sidebarOpen.value = false
  }
  onMounted(() => document.addEventListener('click', onDocClick))
  onBeforeUnmount(() => document.removeEventListener('click', onDocClick))

  async function logout() {
    try {
      await auth.logout() // the login form shows up
    } catch (e) {
      notify.error(errorMessage(e))
    }
  }

    return { route, view, href, useRouter, useAuthStore, useNotify, errorMessage, router, auth, notify, sidebarOpen, items, logout }
  },
  template: `
  <div class="container-scroller">
    <nav id="sidebar" class="sidebar sidebar-offcanvas" :class="{ active: sidebarOpen }">
      <div class="sidebar-brand-wrapper d-none d-lg-flex align-items-center justify-content-center fixed-top">
        <a class="navbar-brand brand-logo-mini" href="">MikroBase<small v-if="auth.user && auth.user.version" class="brand-version">{{ auth.user.version }}</small></a>
      </div>
      <ul class="nav">
        <li class="nav-item nav-category"><span class="nav-link">Sections</span></li>
        <li v-for="item in items" :key="item.name" class="nav-item menu-items" :class="{ active: route.menu === item.name }">
          <a class="nav-link" :href="href(item.name)">
            <span class="menu-icon"><i class="fa fa-lg" :class="item.icon"></i></span>
            <span class="menu-title">{{ item.label }}</span>
          </a>
        </li>
      </ul>
    </nav>

    <div class="container-fluid page-body-wrapper">
      <nav class="navbar p-0 fixed-top d-flex flex-row">
        <div class="navbar-brand-wrapper d-flex d-lg-none align-items-center justify-content-center">
          <a class="navbar-brand brand-logo-mini" href="">MikroBase<small v-if="auth.user && auth.user.version" class="brand-version">{{ auth.user.version }}</small></a>
        </div>
        <div class="navbar-menu-wrapper flex-grow d-flex align-items-stretch">
          <ul class="navbar-nav w-100"><li class="nav-item w-100"></li></ul>
          <div class="navbar-nav navbar-nav-right">
            <div class="nav-item dropdown">
              <DropdownMenu :relative="false" menu-class="navbar-dropdown">
                <template #trigger="{ toggle }">
                  <a class="nav-link cursor-pointer" @click.prevent="toggle">
                    <div class="navbar-profile">
                      <i class="fa fa-user-circle fa-3" aria-hidden="true"></i>
                      <p class="mb-0 d-sm-block navbar-profile-name">{{ auth.user?.username }}</p>
                    </div>
                  </a>
                </template>
                <h6 class="p-2 mb-2 header text-center">User</h6>
                <div class="dropdown-divider"></div>
                <li>
                  <div class="dropdown-item preview-item dropdown-item-list cursor-pointer" @click="router.push('settings')">
                    <span class="fa fa-lg fa-cog"></span><div class="mx-3"><span class="main-text">Settings</span></div>
                  </div>
                </li>
                <li>
                  <div class="dropdown-item preview-item dropdown-item-list cursor-pointer" @click="logout">
                    <span class="fa fa-lg fa-sign-out text-danger"></span><div class="mx-3"><span class="main-text">Log Out</span></div>
                  </div>
                </li>
              </DropdownMenu>
            </div>
          </div>
          <button class="navbar-toggler navbar-toggler-right d-lg-none align-self-center" type="button" aria-label="Menu" @click="sidebarOpen = !sidebarOpen">
            <span class="fa fa-bars"></span>
          </button>
        </div>
      </nav>

      <div class="main-panel">
        <div class="content-wrapper">
          <div v-if="auth.user?.defaultPassword" class="alert alert-warning d-flex justify-content-between align-items-center" role="alert">
            <span><i class="fa fa-warning me-2"></i>You are still using the default password. Please change it.</span>
            <a class="btn btn-warning btn-sm" href="#/settings">Change password</a>
          </div>
          <component :is="view" :key="route.fullPath" />
        </div>
        <footer class="footer">
          <div class="d-sm-flex justify-content-center justify-content-sm-between">
            <span class="text-muted d-block text-center text-sm-start d-sm-inline-block">MikroBase</span>
          </div>
        </footer>
      </div>
    </div>
    <BackToTop />
  </div>
  `,
}
