import { markRaw, reactive, shallowRef } from '../res/vue.esm-browser.prod.js'

// Hash router: #/dashboard, #/sessions, #/password. Every page is a separate view loaded on demand.
const routes = {
  dashboard: { path: '/dashboard', title: 'My account', load: () => import('./views/DashboardView.js') },
  sessions: { path: '/sessions', title: 'Sessions', load: () => import('./views/SessionsView.js') },
  password: { path: '/password', title: 'Password', load: () => import('./views/PasswordView.js') },
}

export const route = reactive({ name: '', fullPath: '' })
export const view = shallowRef(null)
export const href = (name) => '#' + routes[name].path

let ticket = 0
async function resolve() {
  const mine = ++ticket
  const path = (location.hash.replace(/^#/, '') || '/dashboard').split('?')[0]
  const name = Object.keys(routes).find((n) => routes[n].path === path)
  const mod = name ? await routes[name].load() : await import('./views/NotFoundView.js')
  if (mine !== ticket) return
  view.value = markRaw(mod.default)
  route.name = name || 'not-found'
  route.fullPath = path
  document.title = (name ? routes[name].title : 'Not found') + ' · MikroBase'
}

export function startRouter() {
  window.addEventListener('hashchange', resolve)
  return resolve()
}
