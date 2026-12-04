import { reactive } from '../../res/vue.esm-browser.prod.js'
import { authApi } from '../api/index.js'
import { setUnauthorizedHandler } from '../api/http.js'

const state = reactive({
  user: null, // { id, username, name, isMain, defaultPassword }
  get isLoggedIn() {
    return !!this.user
  },
  get isMainOwner() {
    return !!(this.user && this.user.isMain)
  },
  async load() {
    try {
      state.user = await authApi.me()
    } catch {
      state.user = null
    }
  },
  async login(username, password) {
    state.user = await authApi.login(username, password)
  },
  async logout() {
    try {
      await authApi.logout()
    } finally {
      state.user = null
    }
  },
})

// the session ended: show the login form again
setUnauthorizedHandler(() => (state.user = null))

export const useAuthStore = () => state
