import { reactive } from '../../res/vue.esm-browser.prod.js'
import { portalApi } from '../api/index.js'
import { setUnauthorizedHandler } from '../api/http.js'

const state = reactive({
  me: null, // the account: username, enable, seller, profiles[], totals ...
  async load() {
    try {
      state.me = await portalApi.me()
    } catch {
      state.me = null
    }
  },
  async login(username, password, seller) {
    await portalApi.login(username, password, seller)
    await state.load()
  },
  async logout() {
    try {
      await portalApi.logout()
    } finally {
      state.me = null
    }
  },
})
setUnauthorizedHandler(() => (state.me = null))

export const useAuthStore = () => state
