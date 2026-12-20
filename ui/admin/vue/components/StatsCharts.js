import { computed, onMounted, ref, watch } from '../../res/vue.esm-browser.prod.js'
import LineChart from './ui/LineChart.js'
import { statsApi } from '../api/index.js'
import { formatBytes } from '../utils/format.js'
import { errorMessage } from '../composables/useNotify.js'

const RANGES = [
  { hours: 1, label: '1 hour' },
  { hours: 6, label: '6 hours' },
  { hours: 24, label: '24 hours' },
  { hours: 72, label: '3 days' },
  { hours: 168, label: '7 days' },
  { hours: 720, label: '30 days' },
]

// The history graphs of the dashboard: RADIUS traffic and requests (every owner, of its own routers),
// and the server / process load (main owner only).
export default {
  name: 'StatsCharts',
  components: { LineChart },
  props: { section: { type: String, default: 'radius' }, tick: { type: Number, default: 0 } },
  setup(props) {
    const hours = ref(24)
    const serverHours = ref(1)
    const radius = ref([])
    const server = ref([])
    const error = ref('')

    const rate = (v) => formatBytes(v) + '/s'
    const permille = (v) => (v / 10).toFixed(1) + '%'
    const bytesPerStep = (v) => formatBytes(v)

    // requests of the app API per kind of client
    const appHours = ref(24)
    const appBy = ref('app')
    const app = ref({ times: [], series: [], total: 0, step: 0 })
    const BY = [{ key: 'app', label: 'App version' }, { key: 'os', label: 'OS version' }, { key: 'platform', label: 'Platform' }, { key: 'core', label: 'Core version' }]
    const TONES = ['c1', 'c2', 'c3', 'c4', 'c5', 'c6', 'c7', 'c8', 'secondary']
    async function loadApp() {
      if (props.section !== 'app') return
      try {
        app.value = await statsApi.clients(appHours.value, appBy.value)
        error.value = ''
      } catch (e) { error.value = errorMessage(e) }
    }
    const appSeries = computed(() => (app.value.series || []).map((s, i) => ({ label: s.name, tone: TONES[Math.min(i, TONES.length - 1)], values: s.values })))
    const appRows = computed(() => (app.value.series || []).map((s, i) => ({ name: s.name, total: s.total, tone: TONES[Math.min(i, TONES.length - 1)], percent: app.value.total ? Math.round((s.total / app.value.total) * 1000) / 10 : 0 })))
    const count = (v) => Math.round(v).toLocaleString()

    const radiusStep = ref(0)
    const serverStep = ref(0)
    async function loadRadius() {
      if (props.section !== 'radius') return
      try {
        const data = await statsApi.radius(hours.value)
        radius.value = data.points || []
        radiusStep.value = data.step || 0
        error.value = ''
      } catch (e) { error.value = errorMessage(e) }
    }
    async function loadServer() {
      if (props.section !== 'server') return
      try {
        const data = await statsApi.server(serverHours.value)
        server.value = data.points || []
        serverStep.value = data.step || 0
      } catch (e) { error.value = errorMessage(e) }
    }
    const col = (rows, k) => rows.map((p) => Number(p[k] || 0))

    const rTimes = computed(() => radius.value.map((p) => p.t))
    const traffic = computed(() => [
      { label: 'Download', tone: 'primary', values: col(radius.value, 'downloadBytes') },
      { label: 'Upload', tone: 'info', values: col(radius.value, 'uploadBytes') },
    ])
    const requests = computed(() => [
      { label: 'Auth requests', tone: 'primary', values: col(radius.value, 'authRequests') },
      { label: 'Accepted', tone: 'success', values: col(radius.value, 'authAccepts') },
      { label: 'Rejected', tone: 'danger', values: col(radius.value, 'authRejects') },
      { label: 'Accounting', tone: 'warning', values: col(radius.value, 'acctRequests') },
    ])
    const totals = computed(() => ({
      down: col(radius.value, 'downloadBytes').reduce((a, b) => a + b, 0),
      up: col(radius.value, 'uploadBytes').reduce((a, b) => a + b, 0),
      req: col(radius.value, 'authRequests').reduce((a, b) => a + b, 0) + col(radius.value, 'acctRequests').reduce((a, b) => a + b, 0),
    }))

    const sTimes = computed(() => server.value.map((p) => p.t))
    const cpu = computed(() => [
      { label: 'Server', tone: 'primary', values: col(server.value, 'cpu').map((v) => v * 10) },
      { label: 'MikroBase', tone: 'warning', values: col(server.value, 'procCpu').map((v) => v * 10) },
    ])
    const mem = computed(() => [
      { label: 'Server used', tone: 'primary', values: col(server.value, 'memUsed') },
      { label: 'MikroBase', tone: 'warning', values: col(server.value, 'procRss') },
    ])
    const net = computed(() => [
      { label: 'Server in', tone: 'primary', values: col(server.value, 'netRx') },
      { label: 'Server out', tone: 'info', values: col(server.value, 'netTx') },
    ])
    const procNet = computed(() => [
      { label: 'MikroBase in', tone: 'success', values: col(server.value, 'procRx') },
      { label: 'MikroBase out', tone: 'warning', values: col(server.value, 'procTx') },
    ])
    const memTotal = computed(() => (server.value.length ? Number(server.value[server.value.length - 1].memTotal || 0) : 0))
    const cpuMax = computed(() => Math.max(1000, ...col(server.value, 'procCpu').map((v) => v * 10)))

    onMounted(() => { loadRadius(); loadServer(); loadApp() })
    watch([appHours, appBy], loadApp)
    watch(hours, loadRadius)
    watch(serverHours, loadServer)
    watch(() => props.tick, () => { loadRadius(); loadServer(); loadApp() })
    const stepText = (v) => (v >= 3600 ? v / 3600 + ' h' : v >= 60 ? Math.round((v / 60) * 10) / 10 + ' min' : v + ' s')
    return { appHours, appBy, app, BY, appSeries, appRows, count, radiusStep, serverStep, stepText, RANGES, hours, serverHours, rTimes, traffic, requests, totals, sTimes, cpu, mem, net, procNet, memTotal, cpuMax, error, formatBytes, rate, permille, bytesPerStep }
  },
  template: `
    <div>
      <div v-if="error" class="alert alert-danger mt-3">{{ error }}</div>
      <div v-if="section === 'radius'" class="row g-3 mt-1">
        <div class="col-12 d-flex align-items-center justify-content-between flex-wrap gap-2">
          <h5 class="mb-0">RADIUS history <small class="text-muted" v-if="radiusStep">· one point = {{ stepText(radiusStep) }}</small></h5>
          <select v-model.number="hours" class="form-control w-auto"><option v-for="r in RANGES" :key="r.hours" :value="r.hours">{{ r.label }}</option></select>
        </div>
        <div class="col-12 col-xl-6"><div class="card h-100"><div class="card-body">
          <h6 class="text-muted">Bandwidth <small>(↓ {{ formatBytes(totals.down) }} · ↑ {{ formatBytes(totals.up) }})</small></h6>
          <LineChart :times="rTimes" :series="traffic" :format="bytesPerStep" />
        </div></div></div>
        <div class="col-12 col-xl-6"><div class="card h-100"><div class="card-body">
          <h6 class="text-muted">Requests <small>({{ totals.req.toLocaleString() }} in total)</small></h6>
          <LineChart :times="rTimes" :series="requests" :format="(v) => Math.round(v).toLocaleString()" />
        </div></div></div>
      </div>
      <div v-else-if="section === 'app'" class="row g-3 mt-1">
        <div class="col-12 d-flex align-items-center justify-content-between flex-wrap gap-2">
          <h5 class="mb-0">App requests <small class="text-muted" v-if="app.step">· one point = {{ stepText(app.step) }}</small></h5>
          <div class="d-flex gap-2">
            <select v-model="appBy" class="form-control w-auto"><option v-for="b in BY" :key="b.key" :value="b.key">By {{ b.label.toLowerCase() }}</option></select>
            <select v-model.number="appHours" class="form-control w-auto"><option v-for="r in RANGES" :key="r.hours" :value="r.hours">{{ r.label }}</option></select>
          </div>
        </div>
        <div class="col-12"><div class="card"><div class="card-body">
          <h6 class="text-muted">Requests sent by the app <small>({{ Number(app.total || 0).toLocaleString() }} in total)</small></h6>
          <p v-if="!appSeries.length" class="text-muted mb-0">No request in this period.</p>
          <LineChart v-else :times="app.times" :series="appSeries" :format="count" />
        </div></div></div>
        <div v-if="appRows.length" class="col-12"><div class="card"><div class="card-body">
          <div class="table-responsive"><table class="table mb-0">
            <thead><tr><th>{{ BY.find((b) => b.key === appBy).label }}</th><th class="text-end">Requests</th><th class="text-end">Share</th></tr></thead>
            <tbody><tr v-for="r in appRows" :key="r.name"><td><i class="fa fa-circle me-2" :class="'text-' + r.tone"></i>{{ r.name }}</td><td class="text-end">{{ r.total.toLocaleString() }}</td><td class="text-end">{{ r.percent }}%</td></tr></tbody>
          </table></div>
        </div></div></div>
      </div>
      <div v-else class="row g-3 mt-1">
        <div class="col-12 d-flex align-items-center justify-content-between flex-wrap gap-2">
          <h5 class="mb-0">Server <small class="text-muted" v-if="serverStep">· one point = {{ stepText(serverStep) }} (average)</small></h5>
          <select v-model.number="serverHours" class="form-control w-auto"><option v-for="r in RANGES" :key="r.hours" :value="r.hours">{{ r.label }}</option></select>
        </div>
        <div class="col-12 col-xl-6"><div class="card h-100"><div class="card-body">
          <h6 class="text-muted">CPU <small>(MikroBase: 100% = one core)</small></h6>
          <LineChart :times="sTimes" :series="cpu" :format="permille" :max="cpuMax" />
        </div></div></div>
        <div class="col-12 col-xl-6"><div class="card h-100"><div class="card-body">
          <h6 class="text-muted">Memory <small v-if="memTotal">(server total {{ formatBytes(memTotal) }})</small></h6>
          <LineChart :times="sTimes" :series="mem" :format="formatBytes" :max="memTotal" />
        </div></div></div>
        <div class="col-12 col-xl-6"><div class="card h-100"><div class="card-body">
          <h6 class="text-muted">Server network</h6>
          <LineChart :times="sTimes" :series="net" :format="rate" />
        </div></div></div>
        <div class="col-12 col-xl-6"><div class="card h-100"><div class="card-body">
          <h6 class="text-muted">MikroBase network</h6>
          <LineChart :times="sTimes" :series="procNet" :format="rate" />
        </div></div></div>
      </div>
    </div>
  `,
}
