// Generated from the Vue SFC layout: one component per file, no build step needed.
import { computed, onMounted, ref } from '../../res/vue.esm-browser.prod.js'
import PageHeader from '../components/ui/PageHeader.js'
import SearchInput from '../components/ui/SearchInput.js'
import { sessionsApi } from '../api/index.js'
import { useCatalogStore } from '../stores/catalog.js'
import { useConfirm } from '../composables/useConfirm.js'
import { useNotify, errorMessage } from '../composables/useNotify.js'
import { useAutoRefresh } from '../composables/useAutoRefresh.js'
import RefreshButton from '../components/ui/RefreshButton.js'
import { useTableSort } from '../composables/useTableSort.js'
import { formatBytes, formatDuration } from '../utils/format.js'

export default {
  name: 'OnlineUsersView',
  components: { PageHeader, SearchInput, RefreshButton },
  props: {},
  setup(props, { emit }) {
  const ZOMBIE_AFTER = 120 // seconds without an accounting packet
  const notify = useNotify()
  const catalog = useCatalogStore()
  const { confirm } = useConfirm()

  const sessions = ref([])
  const now = ref(Math.floor(Date.now() / 1000))
  const loading = ref(true)
  const search = ref('')

  async function load() {
    try {
      const data = await sessionsApi.online()
      sessions.value = data.items ?? data
      now.value = Math.floor(Date.now() / 1000)
    } catch (e) {
      notify.error('Could not load online users: ' + errorMessage(e))
    } finally {
      loading.value = false
    }
  }

  const rows = computed(() =>
    sessions.value.map((s) => ({
      ...s,
      user: s.username,
      userIp: s.framedIp,
      nasIp: catalog.routerName(s.routerId),
      download: s.downloadBytes,
      upload: s.uploadBytes,
      zombie: s.lastUpdate && now.value - s.lastUpdate > Math.max(ZOMBIE_AFTER, 900),
      duration: s.startedAt ? now.value - s.startedAt : 0,
    })),
  )
  const filtered = computed(() => {
    const q = search.value.trim().toLowerCase()
    return q ? rows.value.filter((r) => `${r.user} ${r.nasIp} ${r.userIp} ${r.callingStationId}`.toLowerCase().includes(q)) : rows.value
  })
  const { sorted, toggle, icon } = useTableSort(filtered, {
    user: (r) => r.user.toLowerCase(),
    download: (r) => r.download,
    duration: (r) => r.duration,
  })

  const zombies = computed(() => rows.value.filter((r) => r.zombie))
  const cleaning = ref(false)

  // removes every row that is shown with the "text-danger" class
  async function removeZombies() {
    const list = zombies.value
    if (!list.length) return
    if (!(await confirm({ title: 'Remove red sessions', message: `Disconnect ${list.length} session(s) that are shown in red?`, confirmText: 'Remove all', variant: 'danger' }))) return
    cleaning.value = true
    let done = 0
    try {
      for (const s of list) {
        try {
          await sessionsApi.disconnect(s.id)
          done++
        } catch { /* keep going */ }
      }
    } finally {
      cleaning.value = false
    }
    notify[done === list.length ? 'success' : 'warning'](`${done} of ${list.length} session(s) removed.`)
    await load()
  }

  async function disconnect(s) {
    if (!(await confirm({ title: 'Disconnect session', message: `Disconnect "${s.user}" (${s.userIp})?`, confirmText: 'Disconnect', variant: 'danger' }))) return
    try {
      await sessionsApi.disconnect(s.id)
      sessions.value = sessions.value.filter((x) => x.id !== s.id)
      notify.success(`Session of ${s.user} was removed.`)
    } catch (e) {
      notify.error(errorMessage(e))
    }
  }

  onMounted(async () => { await catalog.loadRouters().catch(() => {}); await load() })
  const { left, spinning, refresh } = useAutoRefresh(load, 20)

    return { left, spinning, refresh, zombies, cleaning, removeZombies, useConfirm, useNotify, errorMessage, usePolling, useTableSort, formatBytes, formatDuration, ZOMBIE_AFTER, notify, confirm, sessions, now, loading, search, load, rows, filtered, sorted, toggle, icon, disconnect }
  },
  template: `
  <div class="row"><div class="grid-margin"><div class="card"><div class="card-body">
    <PageHeader title="Online Users">
      <RefreshButton :spinning="spinning" :left="left" @click="refresh" />
      <button class="btn btn-outline-danger btn-sm" :disabled="!zombies.length || cleaning" title="Disconnect every red (silent) session" @click="removeZombies">
        <i class="fa fa-trash me-1"></i>Remove red ({{ zombies.length }})
      </button>
    </PageHeader>
    <SearchInput v-model="search" :count="filtered.length" />
    <div class="table-responsive">
      <table class="table table-hover">
        <thead>
          <tr>
            <th width="2%">#</th>
            <th width="2%"></th>
            <th class="sortable" @click="toggle('user')">User<i class="fa" :class="icon('user')"></i></th>
            <th style="min-width: 130px">Router</th>
            <th style="min-width: 130px">User-IP</th>
            <th class="sortable" @click="toggle('download')">Download<i class="fa" :class="icon('download')"></i></th>
            <th>Upload</th>
            <th class="sortable" @click="toggle('duration')">Connected<i class="fa" :class="icon('duration')"></i></th>
          </tr>
        </thead>
        <tbody>
          <tr v-for="(s, i) in sorted" :key="s.id">
            <td>{{ i + 1 }}</td>
            <td class="text-center"><a class="fa fa-lg fa-close cursor-pointer" title="Disconnect" @click="disconnect(s)"></a></td>
            <td :class="{ 'text-danger': s.zombie }" :title="s.zombie ? 'No update for a long time' : ''">{{ s.user }}</td>
            <td>{{ s.nasIp }}</td>
            <td>{{ s.userIp }}</td>
            <td>{{ formatBytes(s.download) }}</td>
            <td>{{ formatBytes(s.upload) }}</td>
            <td>{{ s.startedAt ? formatDuration(s.duration, { parts: 2 }) : '—' }}</td>
          </tr>
          <tr v-if="!loading && !sorted.length"><td colspan="8" class="text-center text-muted py-4">No online users.</td></tr>
        </tbody>
      </table>
    </div>
  </div></div></div></div>
  `,
}
