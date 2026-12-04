import { reactive } from '../../res/vue.esm-browser.prod.js'
import { profilesApi, routersApi } from '../api/index.js'

/** Lookup lists shared by several screens: the profiles and the routers of the owner. */
const state = reactive({
  profiles: [],
  routers: [],
  async loadProfiles(force = false) {
    if (state.profiles.length && !force) return
    state.profiles = (await profilesApi.list()).sort((a, b) => a.name.localeCompare(b.name))
  },
  async loadRouters() {
    state.routers = await routersApi.list()
  },
  routerName: (id) => state.routers.find((r) => r.id === id)?.name ?? String(id),
})

export const useCatalogStore = () => state
