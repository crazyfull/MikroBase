import { computed, onMounted } from '../../res/vue.esm-browser.prod.js'
import PageHeader from '../components/ui/PageHeader.js'
import { useAuthStore } from '../stores/auth.js'
import { usePolling } from '../composables/usePolling.js'
import { formatBytes, formatDuration } from '../utils/format.js'

export default {
  name: 'DashboardView',
  components: { PageHeader },
  setup() {
    const auth = useAuthStore()
    const me = computed(() => auth.me)
    const date = (t) => (t ? new Date(t * 1000).toLocaleString() : '—')
    const tone = (s) => (s === 'active' ? 'success' : s === 'waiting' ? 'warning' : 'danger')

    // one meter for download / upload / both: remaining of the limit
    const meters = (p) =>
      [
        { key: 'total', label: 'Traffic', remaining: p.totalRemaining, limit: p.totalLimit },
        { key: 'dl', label: 'Download', remaining: p.downloadRemaining, limit: p.downloadLimit },
        { key: 'ul', label: 'Upload', remaining: p.uploadRemaining, limit: p.uploadLimit },
      ].filter((m) => m.limit > 0)
    const percent = (m) => Math.max(0, Math.min(100, (Math.max(0, m.remaining) / m.limit) * 100))
    const barClass = (m) => (percent(m) < 10 ? 'bg-danger' : percent(m) < 25 ? 'bg-warning' : 'bg-success')

    function timeLine(p) {
      if (p.status === 'waiting') return `Starts with your first login (${p.validitySeconds ? formatDuration(p.validitySeconds, { parts: 2 }) : 'no time limit'})`
      if (p.status === 'expired') return `Expired ${date(p.endedAt)}` + (p.expiresAt && p.remainingSeconds > 0 ? ` · ${formatDuration(p.remainingSeconds, { parts: 3 })} were left` : '')
      if (!p.expiresAt) return 'No time limit'
      return `${formatDuration(p.remainingSeconds, { parts: 3 })} left · ends ${date(p.expiresAt)}`
    }

    const refresh = () => auth.load()
    onMounted(refresh)
    usePolling(refresh, 30_000)
    return { me, date, tone, meters, percent, barClass, timeLine, formatBytes, formatDuration }
  },
  template: `
  <div v-if="me">
    <div class="card mb-3"><div class="card-body">
      <PageHeader :title="me.username">
        <span class="badge" :class="me.enable ? 'badge-success' : 'badge-danger'">{{ me.enable ? 'enabled' : 'disabled' }}</span>
        <span v-if="me.onlineSessions" class="badge badge-info">{{ me.onlineSessions }} online now</span>
      </PageHeader>
      <div class="row">
        <div class="col-6 col-md-3 mb-3"><div class="text-muted small">Provider</div><div>{{ me.seller || '—' }}</div></div>
        <div class="col-6 col-md-3 mb-3"><div class="text-muted small">Devices at once</div><div>{{ me.sharedUsers }}</div></div>
        <div class="col-6 col-md-3 mb-3"><div class="text-muted small">Total download</div><div>{{ formatBytes(me.totalDownload) }}</div></div>
        <div class="col-6 col-md-3 mb-3"><div class="text-muted small">Total upload</div><div>{{ formatBytes(me.totalUpload) }}</div></div>
        <div class="col-6 col-md-3 mb-3"><div class="text-muted small">Total connected time</div><div>{{ formatDuration(me.totalUptime, { parts: 3, years: true }) }}</div></div>
        <div class="col-6 col-md-3 mb-3"><div class="text-muted small">Account created</div><div>{{ date(me.createdAt) }}</div></div>
      </div>
    </div></div>

    <div v-if="!me.profiles.length" class="card"><div class="card-body text-center text-muted py-4">You have no service yet. Contact your provider.</div></div>
    <div v-for="p in me.profiles" :key="p.id" class="card mb-3"><div class="card-body">
      <div class="d-flex justify-content-between align-items-center mb-2">
        <h5 class="mb-0">{{ p.nameForUsers || p.name }}</h5>
        <span class="badge" :class="'badge-' + tone(p.status)">{{ p.status }}</span>
      </div>
      <p class="mb-3"><i class="fa fa-clock-o me-2 text-muted"></i>{{ timeLine(p) }}</p>
      <div v-for="m in meters(p)" :key="m.key" class="mb-3">
        <div class="d-flex justify-content-between small"><span>{{ m.label }}</span><span class="text-muted">{{ formatBytes(Math.max(0, m.remaining)) }} left of {{ formatBytes(m.limit) }}</span></div>
        <div class="progress mt-1"><div class="progress-bar" :class="barClass(m)" role="progressbar" :style="{ width: percent(m) + '%' }"></div></div>
      </div>
      <p v-if="!meters(p).length" class="text-muted mb-2">Unlimited volume</p>
      <p v-if="p.rateUpload || p.rateDownload" class="text-muted small mb-0"><i class="fa fa-tachometer me-1"></i>Speed: ↓ {{ p.rateDownload || 'unlimited' }} · ↑ {{ p.rateUpload || 'unlimited' }}</p>
    </div></div>
  </div>
  `,
}
