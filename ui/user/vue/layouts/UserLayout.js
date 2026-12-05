import { onBeforeUnmount, onMounted, ref, watch } from '../../res/vue.esm-browser.prod.js'
import { route, view, href } from '../router.js'
import { useAuthStore } from '../stores/auth.js'
import { useNotify, errorMessage } from '../composables/useNotify.js'

export default {
  name: 'UserLayout',
  setup() {
    const auth = useAuthStore()
    const notify = useNotify()
    const sidebarOpen = ref(false)
    const items = [
      { name: 'dashboard', label: 'My account', icon: 'fa-dashboard' },
      { name: 'sessions', label: 'Sessions', icon: 'fa-history' },
      { name: 'password', label: 'Password', icon: 'fa-key' },
    ]
    watch(() => route.fullPath, () => (sidebarOpen.value = false))
    function onDocClick(e) {
      if (!sidebarOpen.value) return
      if (e.target.closest('#sidebar') || e.target.closest('.navbar-toggler')) return
      sidebarOpen.value = false
    }
    onMounted(() => document.addEventListener('click', onDocClick))
    onBeforeUnmount(() => document.removeEventListener('click', onDocClick))
    async function logout() {
      try { await auth.logout() } catch (e) { notify.error(errorMessage(e)) }
    }
    return { auth, route, view, href, sidebarOpen, items, logout }
  },
  template: `
  <div class="container-scroller">
    <nav id="sidebar" class="sidebar sidebar-offcanvas" :class="{ active: sidebarOpen }">
      <div class="sidebar-brand-wrapper d-none d-lg-flex align-items-center justify-content-center fixed-top">
        <a class="navbar-brand brand-logo-mini" href="#/dashboard">MikroBase</a>
      </div>
      <ul class="nav">
        <li class="nav-item nav-category"><span class="nav-link">Sections</span></li>
        <li v-for="item in items" :key="item.name" class="nav-item menu-items" :class="{ active: route.name === item.name }">
          <a class="nav-link" :href="href(item.name)">
            <span class="menu-icon"><i class="fa fa-lg" :class="item.icon"></i></span>
            <span class="menu-title">{{ item.label }}</span>
          </a>
        </li>
        <li class="nav-item menu-items">
          <a class="nav-link cursor-pointer" @click.prevent="logout">
            <span class="menu-icon"><i class="fa fa-lg fa-sign-out text-danger"></i></span>
            <span class="menu-title">Log out</span>
          </a>
        </li>
      </ul>
    </nav>

    <div class="container-fluid page-body-wrapper">
      <nav class="navbar p-0 fixed-top d-flex flex-row">
        <div class="navbar-brand-wrapper d-flex d-lg-none align-items-center justify-content-center">
          <a class="navbar-brand brand-logo-mini" href="#/dashboard">MikroBase</a>
        </div>
        <div class="navbar-menu-wrapper flex-grow d-flex align-items-stretch">
          <ul class="navbar-nav w-100"><li class="nav-item w-100"></li></ul>
          <div class="navbar-nav navbar-nav-right">
            <div class="nav-item"><a class="nav-link"><div class="navbar-profile"><i class="fa fa-user-circle fa-3" aria-hidden="true"></i><p class="mb-0 d-sm-block navbar-profile-name">{{ auth.me?.username }}</p></div></a></div>
          </div>
          <button class="navbar-toggler navbar-toggler-right d-lg-none align-self-center" type="button" aria-label="Menu" @click="sidebarOpen = !sidebarOpen">
            <span class="fa fa-bars"></span>
          </button>
        </div>
      </nav>
      <div class="main-panel">
        <div class="content-wrapper"><component :is="view" :key="route.fullPath" /></div>
        <footer class="footer"><div class="d-sm-flex justify-content-center"><span class="text-muted">{{ auth.me?.seller || 'MikroBase' }}</span></div></footer>
      </div>
    </div>
  </div>
  `,
}
