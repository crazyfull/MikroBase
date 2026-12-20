import { computed, onMounted, ref } from '../../res/vue.esm-browser.prod.js'
import PageHeader from '../components/ui/PageHeader.js'
import DonutChart from '../components/ui/DonutChart.js'
import { statsApi } from '../api/index.js'
import { useNotify, errorMessage } from '../composables/useNotify.js'
import { useAutoRefresh } from '../composables/useAutoRefresh.js'
import StatsCharts from '../components/StatsCharts.js'
import { useAuthStore } from '../stores/auth.js'
import AppTabs from '../components/ui/AppTabs.js'
import RefreshButton from '../components/ui/RefreshButton.js'
import { formatBytes } from '../utils/format.js'

// Only classes that already exist in res/style.css are used here: badge-*, icon-box-*, text-*, progress, bg-*.
export default {
  name: 'DashboardView',
  components: { PageHeader, DonutChart, RefreshButton, StatsCharts, AppTabs },
  setup() {
    const notify = useNotify()
    const auth = useAuthStore()
    const tick = ref(0)
    const tab = ref('overview')
    const tabs = computed(() => [{ key: 'overview', label: 'Overview' }, { key: 'radius', label: 'RADIUS traffic' }, { key: 'app', label: 'App requests' }, ...(auth.isMainOwner ? [{ key: 'server', label: 'Server' }] : [])])
    const stats = ref(null)
    const updatedAt = ref('')
    const loading = ref(false)
    const error = ref('')

    const GROUPS = [
      { key: 'active', label: 'Active', icon: 'fa-wifi', tone: 'success' },
      { key: 'expired', label: 'Expired', icon: 'fa-history', tone: 'danger' },
      { key: 'unused', label: 'Unused', icon: 'fa-hourglass-half', tone: 'warning' },
      { key: 'noProfile', label: 'No profile', icon: 'fa-user-times', tone: 'secondary' },
    ]

    async function load() {
      loading.value = true
      try {
        const data = await statsApi.get()
        const g = (x = {}) => ({ count: Number(x.count ?? 0), download: Number(x.download ?? 0), upload: Number(x.upload ?? 0) })
        const sum = (k) => ['active', 'expired', 'unused', 'noProfile'].reduce((a, n) => a + g(data[n])[k], 0)
        stats.value = {
          active: g(data.active), expired: g(data.expired), unused: g(data.unused), noProfile: g(data.noProfile),
          total: { count: sum('count'), download: sum('download'), upload: sum('upload') },
          online: Number(data.online ?? 0), disabled: Number(data.disabled ?? 0), routers: Number(data.routers ?? 0), profiles: Number(data.profiles ?? 0),
        }
        updatedAt.value = new Date().toLocaleTimeString()
        tick.value++
        error.value = ''
      } catch (e) {
        error.value = errorMessage(e)
        notify.error(error.value)
      } finally {
        loading.value = false
      }
    }

    const total = computed(() => stats.value?.total)
    const summary = computed(() =>
      total.value
        ? [
            { label: 'Total users', value: total.value.count.toLocaleString() },
            { label: 'Online now', value: stats.value.online.toLocaleString() },
            { label: 'Disabled users', value: stats.value.disabled.toLocaleString() },
            { label: 'Total download', value: formatBytes(total.value.download) },
            { label: 'Total upload', value: formatBytes(total.value.upload) },
          ]
        : [],
    )
    const counts = computed(() => GROUPS.map((g) => stats.value?.[g.key].count ?? 0))
    const percent = (i) => (total.value?.count ? ((counts.value[i] / total.value.count) * 100).toFixed(1) : '0.0')
    const segments = computed(() => GROUPS.map((g, i) => ({ label: g.label, value: counts.value[i], tone: g.tone })))

    const maxTraffic = computed(() => Math.max(1, ...GROUPS.flatMap((g) => [stats.value?.[g.key].download ?? 0, stats.value?.[g.key].upload ?? 0])))
    const barWidth = (key, kind) => ((stats.value?.[key][kind] ?? 0) / maxTraffic.value) * 100

    const { left, spinning, refresh } = useAutoRefresh(load, 60)

    return { auth, tick, tab, tabs, left, spinning, refresh, formatBytes, stats, updatedAt, loading, error, GROUPS, load, summary, percent, segments, barWidth }
  },
  template: `
    <div class="card"><div class="card-body">
      <PageHeader title="Dashboard">
        <span class="text-muted small" v-if="updatedAt">Updated: {{ updatedAt }}</span>
        <RefreshButton :spinning="spinning" :left="left" @click="refresh" />
      </PageHeader>

      <div v-if="error && !stats" class="alert alert-danger">{{ error }}</div>

      <AppTabs v-model="tab" :tabs="tabs">
      <template v-if="stats && tab === 'overview'">
        <div class="row g-3 mb-3">
          <div v-for="s in summary" :key="s.label" class="col-6 col-md-4 col-xl">
            <div class="card"><div class="card-body text-center">
              <p class="text-muted mb-1">{{ s.label }}</p>
              <h3 class="summary-num mb-0">{{ s.value }}</h3>
            </div></div>
          </div>
        </div>

        <div class="row g-3 mb-3">
          <div v-for="g in GROUPS" :key="g.key" class="col-12 col-md-6 col-xl-3">
            <div class="card h-100"><div class="card-body">
              <div class="d-flex align-items-center justify-content-between mb-3">
                <div class="d-flex align-items-center gap-2">
                  <div class="icon" :class="'icon-box-' + g.tone"><span class="fa icon-item" :class="g.icon"></span></div>
                  <h5 class="mb-0">{{ g.label }}</h5>
                </div>
                <span class="badge fs-5" :class="'badge-' + g.tone">{{ stats[g.key].count.toLocaleString() }}</span>
              </div>
              <table class="table table-borderless mb-0">
                <tr><td class="text-muted ps-0">Download</td><td class="text-end pe-0">{{ formatBytes(stats[g.key].download) }}</td></tr>
                <tr><td class="text-muted ps-0">Upload</td><td class="text-end pe-0">{{ formatBytes(stats[g.key].upload) }}</td></tr>
                <tr><td class="text-muted ps-0">Traffic</td><td class="text-end pe-0 fw-bold" :class="'text-' + g.tone">{{ formatBytes(stats[g.key].download + stats[g.key].upload) }}</td></tr>
              </table>
            </div></div>
          </div>
        </div>

        <div class="row g-3">
          <div class="col-12 col-lg-5">
            <div class="card h-100"><div class="card-body">
              <h6 class="text-muted mb-3">User distribution</h6>
              <DonutChart :segments="segments" />
              <div class="d-flex flex-wrap gap-3 mt-3 justify-content-center small text-muted">
                <span v-for="(g, i) in GROUPS" :key="g.key"><i class="fa fa-circle me-1" :class="'text-' + g.tone"></i>{{ g.label }} {{ percent(i) }}%</span>
              </div>
            </div></div>
          </div>
          <div class="col-12 col-lg-7">
            <div class="card h-100"><div class="card-body">
              <h6 class="text-muted mb-3">Download vs upload per group</h6>
              <div v-for="g in GROUPS" :key="g.key" class="mb-3">
                <div class="d-flex justify-content-between small">
                  <span>{{ g.label }}</span>
                  <span class="text-muted">↓ {{ formatBytes(stats[g.key].download) }} · ↑ {{ formatBytes(stats[g.key].upload) }}</span>
                </div>
                <div class="progress mt-1"><div class="progress-bar bg-primary" role="progressbar" :style="{ width: barWidth(g.key, 'download') + '%' }"></div></div>
                <div class="progress mt-1"><div class="progress-bar bg-info" role="progressbar" :style="{ width: barWidth(g.key, 'upload') + '%' }"></div></div>
              </div>
              <div class="d-flex gap-2 justify-content-center">
                <span class="badge badge-primary">Download</span>
                <span class="badge badge-info">Upload</span>
              </div>
            </div></div>
          </div>
        </div>
      </template>
      <StatsCharts v-if="tab === 'radius'" section="radius" :tick="tick" />
      <StatsCharts v-else-if="tab === 'app'" section="app" :tick="tick" />
      <StatsCharts v-else-if="tab === 'server' && auth.isMainOwner" section="server" :tick="tick" />
      <div v-else-if="loading && !stats" class="text-center text-muted py-5">Loading statistics...</div>
      </AppTabs>
    </div></div>
  `,
}
