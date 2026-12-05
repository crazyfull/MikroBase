import { onMounted, ref } from '../../res/vue.esm-browser.prod.js'
import PageHeader from '../components/ui/PageHeader.js'
import { portalApi } from '../api/index.js'
import { useNotify, errorMessage } from '../composables/useNotify.js'
import { usePolling } from '../composables/usePolling.js'
import { formatBytes, formatDuration } from '../utils/format.js'

export default {
  name: 'SessionsView',
  components: { PageHeader },
  setup() {
    const notify = useNotify()
    const sessions = ref([])
    const loaded = ref(false)
    const now = ref(Math.floor(Date.now() / 1000))
    async function load() {
      try {
        const data = await portalApi.sessions(100)
        sessions.value = Array.isArray(data) ? data : data.items ?? []
        now.value = Math.floor(Date.now() / 1000)
      } catch (e) {
        notify.error(errorMessage(e))
      } finally {
        loaded.value = true
      }
    }
    const date = (t) => (t ? new Date(t * 1000).toLocaleString() : '—')
    const duration = (s) => formatDuration((s.active ? now.value : s.endedAt || s.lastUpdate) - s.startedAt, { parts: 2 })
    onMounted(load)
    usePolling(load, 15_000)
    return { sessions, loaded, date, duration, formatBytes }
  },
  template: `
  <div class="card"><div class="card-body">
    <PageHeader title="Sessions" />
    <div class="table-responsive">
      <table class="table table-hover table-sm">
        <thead><tr><th>Started</th><th>Duration</th><th>IP</th><th>Download</th><th>Upload</th><th>State</th></tr></thead>
        <tbody>
          <tr v-for="s in sessions" :key="s.id">
            <td>{{ date(s.startedAt) }}</td><td>{{ duration(s) }}</td><td>{{ s.framedIp }}</td>
            <td>{{ formatBytes(s.downloadBytes) }}</td><td>{{ formatBytes(s.uploadBytes) }}</td>
            <td><span v-if="s.active" class="badge badge-success">online</span><span v-else class="text-muted">ended</span></td>
          </tr>
          <tr v-if="loaded && !sessions.length"><td colspan="6" class="text-center text-muted py-4">No sessions yet.</td></tr>
        </tbody>
      </table>
    </div>
    <p class="text-muted small mb-0">The newest sessions are shown.</p>
  </div></div>
  `,
}
