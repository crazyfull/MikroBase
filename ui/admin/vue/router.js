import { markRaw, reactive, shallowRef } from '../res/vue.esm-browser.prod.js'
import { useAuthStore } from './stores/auth.js'

// Tiny hash router: #/users, #/users/12 ... Views are loaded on demand.
const routes = {
  dashboard: { path: '/dashboard', title: 'Dashboard', load: () => import('./views/DashboardView.js') },
  users: { path: '/users', title: 'Users', load: () => import('./views/UsersView.js') },
  user: { path: '/users/:id', title: 'User', menu: 'users', load: () => import('./views/UserDetailView.js') },
  online: { path: '/online', title: 'Online users', load: () => import('./views/OnlineUsersView.js') },
  profiles: { path: '/profiles', title: 'Profiles', load: () => import('./views/ProfilesView.js') },
  traffic: { path: '/traffic', title: 'Traffic', load: () => import('./views/TrafficView.js') },
  vpn: { path: '/vpn', title: 'VPN', load: () => import('./views/VpnView.js') },
  cloud: { path: '/cloud', title: 'Cloud', load: () => import('./views/CloudView.js') },
  routers: { path: '/routers', title: 'Routers', load: () => import('./views/RoutersView.js') },
  owners: { path: '/owners', title: 'Members', mainOnly: true, load: () => import('./views/OwnersView.js') },
  settings: { path: '/settings', title: 'Settings', load: () => import('./views/SettingsView.js') },
}

export const route = reactive({ name: '', menu: '', params: {}, fullPath: '' })
export const view = shallowRef(null)
export const href = (name, params = {}) => '#' + routes[name].path.replace(/:(\w+)/g, (_, k) => params[k])

function match(path) {
  for (const [name, r] of Object.entries(routes)) {
    const names = []
    const re = new RegExp('^' + r.path.replace(/:(\w+)/g, (_, k) => (names.push(k), '([^/]+)')) + '$')
    const m = re.exec(path)
    if (m) return { name, params: Object.fromEntries(names.map((k, i) => [k, decodeURIComponent(m[i + 1])])) }
  }
  return null
}

let ticket = 0
async function resolve() {
  const mine = ++ticket
  const path = (location.hash.replace(/^#/, '') || '/dashboard').split('?')[0]
  const found = match(path)
  if (found && routes[found.name].mainOnly && !useAuthStore().isMainOwner) {
    location.replace('#/dashboard')
    return
  }
  const mod = found ? await routes[found.name].load() : await import('./views/NotFoundView.js')
  if (mine !== ticket) return // a newer navigation won
  view.value = markRaw(mod.default)
  route.name = found ? found.name : 'not-found'
  route.menu = found ? routes[found.name].menu || found.name : ''
  route.params = found ? found.params : {}
  route.fullPath = path
  document.title = (found ? routes[found.name].title + ' · ' : '') + 'MikroBase'
}

export const useRouter = () => ({
  push: (name, params) => (location.hash = href(name, params).slice(1)),
  replace: (name, params) => location.replace(href(name, params)),
  href,
})

export function startRouter() {
  window.addEventListener('hashchange', resolve)
  return resolve()
}
