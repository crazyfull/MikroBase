import { computed, onMounted, reactive, ref } from '../../res/vue.esm-browser.prod.js'
import PageHeader from '../components/ui/PageHeader.js'
import AppModal from '../components/ui/AppModal.js'
import AppTabs from '../components/ui/AppTabs.js'
import BaseButton from '../components/ui/BaseButton.js'
import SwitchToggle from '../components/ui/SwitchToggle.js'
import HelpTip from '../components/ui/HelpTip.js'
import { vpnApi } from '../api/index.js'
import { useConfirm } from '../composables/useConfirm.js'
import { useNotify, errorMessage } from '../composables/useNotify.js'
import { flagOf, renderMarkdown } from '../utils/markdown.js'

const COUNTRIES = {
  AE: 'United Arab Emirates', AM: 'Armenia', AT: 'Austria', AU: 'Australia', AZ: 'Azerbaijan', BE: 'Belgium', BG: 'Bulgaria', BR: 'Brazil',
  CA: 'Canada', CH: 'Switzerland', CN: 'China', CY: 'Cyprus', CZ: 'Czechia', DE: 'Germany', DK: 'Denmark', EE: 'Estonia', ES: 'Spain',
  FI: 'Finland', FR: 'France', GB: 'United Kingdom', GE: 'Georgia', GR: 'Greece', HK: 'Hong Kong', HU: 'Hungary', IE: 'Ireland', IL: 'Israel',
  IN: 'India', IQ: 'Iraq', IR: 'Iran', IS: 'Iceland', IT: 'Italy', JP: 'Japan', KR: 'South Korea', KZ: 'Kazakhstan', LT: 'Lithuania',
  LU: 'Luxembourg', LV: 'Latvia', MD: 'Moldova', MX: 'Mexico', NL: 'Netherlands', NO: 'Norway', PL: 'Poland', PT: 'Portugal', QA: 'Qatar',
  RO: 'Romania', RS: 'Serbia', RU: 'Russia', SA: 'Saudi Arabia', SE: 'Sweden', SG: 'Singapore', SK: 'Slovakia', TR: 'Turkey', UA: 'Ukraine',
  US: 'United States', ZA: 'South Africa',
}

const emptyConfig = () => ({
  name: '', host: '', port: 443, country: '', protocol: 'tcp', sni: '', udpOverTcp: false, minTunnels: 1, maxTunnels: 4, enable: true,
  headerFormat: 'text', headerValue: '',
})
const emptyNotice = () => ({ title: '', body: '', direction: 'auto', maxViews: 0, enable: true, startsAt: '', endsAt: '' })

const toLocalInput = (ts) => {
  if (!ts) return ''
  const d = new Date(ts * 1000)
  const p = (n) => String(n).padStart(2, '0')
  return d.getFullYear() + '-' + p(d.getMonth() + 1) + '-' + p(d.getDate()) + 'T' + p(d.getHours()) + ':' + p(d.getMinutes())
}
const fromLocalInput = (text) => (text ? Math.floor(new Date(text).getTime() / 1000) : 0)

export default {
  name: 'VpnView',
  components: { PageHeader, AppModal, AppTabs, BaseButton, SwitchToggle, HelpTip },
  setup() {
    const notify = useNotify()
    const { confirm } = useConfirm()
    const tab = ref('configs')
    const tabs = [{ key: 'configs', label: 'Servers' }, { key: 'notices', label: 'Notices' }, { key: 'settings', label: 'Settings' }]
    const loaded = ref(false)
    const configs = ref([])
    const notices = ref([])
    const settings = reactive({ dns: '', refreshMinutes: 30, reconnectDelaySeconds: 15 })
    const busy = reactive({})

    async function load() {
      try {
        const data = await vpnApi.all()
        configs.value = data.configs || []
        notices.value = data.notices || []
        settings.dns = data.settings.dns || ''
        settings.refreshMinutes = data.settings.refreshMinutes || 30
        settings.reconnectDelaySeconds = data.settings.reconnectDelaySeconds || 15
      } catch (e) {
        notify.error(errorMessage(e))
      } finally {
        loaded.value = true
      }
    }
    async function run(key, fn, done) {
      busy[key] = true
      try {
        await fn()
        if (done) notify.success(done)
        return true
      } catch (e) {
        notify.error(errorMessage(e))
        return false
      } finally {
        busy[key] = false
      }
    }

    // ---------------- settings
    const saveSettings = () => run('settings', async () => { await vpnApi.saveSettings({ dns: settings.dns.trim(), refreshMinutes: Number(settings.refreshMinutes), reconnectDelaySeconds: Number(settings.reconnectDelaySeconds) }); await load() }, 'The settings were saved.')
    const appAddress = computed(() => location.origin)

    // ---------------- configs
    const cfgOpen = ref(false)
    const cfgId = ref(null)
    const cfg = reactive(emptyConfig())
    function openConfig(c) {
      Object.assign(cfg, emptyConfig())
      cfgId.value = null
      if (c) {
        cfgId.value = c.id
        const plain = !c.headerText.includes('\\x')
        Object.assign(cfg, {
          name: c.name, host: c.host, port: c.port, country: c.country, protocol: c.protocol,
          sni: c.sni, udpOverTcp: c.udpOverTcp, minTunnels: c.minTunnels, maxTunnels: c.maxTunnels, enable: c.enable,
          headerFormat: plain ? 'text' : 'hex', headerValue: plain ? c.headerText : c.headerHex,
        })
      }
      cfgOpen.value = true
    }
    function switchHeaderFormat(format) {
      // only the display changes: the server converts, so a binary header cannot be damaged by the text box
      const old = cfg.headerFormat
      if (old === format) return
      const current = cfgId.value ? configs.value.find((c) => c.id === cfgId.value) : null
      if (current && cfg.headerValue === (old === 'text' ? current.headerText : current.headerHex)) cfg.headerValue = format === 'text' ? current.headerText : current.headerHex
      cfg.headerFormat = format
    }
    const headerBox = ref(null)
    function insertInHeader(token) {
      const el = headerBox.value
      const start = el ? el.selectionStart : cfg.headerValue.length
      const end = el ? el.selectionEnd : cfg.headerValue.length
      cfg.headerValue = cfg.headerValue.slice(0, start) + token + cfg.headerValue.slice(end)
    }
    const headerBytes = computed(() => {
      const v = cfg.headerValue
      if (cfg.headerFormat === 'hex') { const digits = v.replace(/0x|[\s:,-]/gi, ''); return Math.floor(digits.length / 2) }
      // [crlf] and [host] are replaced by the server: two bytes and the host / SNI name
      const withNames = v.replace(/\[crlf\]/gi, '\r\n').replace(/\[host\]/gi, cfg.sni.trim() || cfg.host.trim())
      return new TextEncoder().encode(withNames.replace(/\\x[0-9a-fA-F]{2}/g, '\0').replace(/\\[rnt0\\]/g, '\0')).length
    })
    async function saveConfig() {
      if (!cfg.name.trim() || !cfg.host.trim()) return notify.error('The name and the host are required.')
      const body = {
        name: cfg.name.trim(), host: cfg.host.trim(), port: Number(cfg.port), country: cfg.country.trim().toUpperCase(), protocol: cfg.protocol,
        sni: cfg.sni.trim(), udpOverTcp: cfg.udpOverTcp, minTunnels: Number(cfg.minTunnels), maxTunnels: Number(cfg.maxTunnels),
        enable: cfg.enable, header: cfg.headerValue === '' ? null : { format: cfg.headerFormat, value: cfg.headerValue },
      }
      const ok = await run('config', async () => { if (cfgId.value) await vpnApi.updateConfig(cfgId.value, body); else await vpnApi.createConfig(body); await load() }, 'The server was saved.')
      if (ok) cfgOpen.value = false
    }
    async function removeConfig(c) {
      if (!(await confirm({ title: 'Delete server', message: 'Delete "' + c.name + '"? The app removes it at its next update.', confirmText: 'Delete', variant: 'danger' }))) return
      await run('config', async () => { await vpnApi.removeConfig(c.id); await load() }, 'The server was deleted.')
    }
    async function toggleConfig(c, value) {
      await run('config', async () => { await vpnApi.updateConfig(c.id, { enable: value }); await load() })
    }
    async function move(index, delta) {
      const ids = configs.value.map((c) => c.id)
      const target = index + delta
      if (target < 0 || target >= ids.length) return
      ;[ids[index], ids[target]] = [ids[target], ids[index]]
      await run('config', async () => { await vpnApi.orderConfigs(ids); await load() })
    }

    // ---------------- notices
    const ntOpen = ref(false)
    const ntId = ref(null)
    const nt = reactive(emptyNotice())
    const preview = computed(() => renderMarkdown(nt.body))
    function openNotice(n) {
      Object.assign(nt, emptyNotice())
      ntId.value = null
      if (n) {
        ntId.value = n.id
        Object.assign(nt, { title: n.title, body: n.body, direction: n.direction, maxViews: n.maxViews, enable: n.enable, startsAt: toLocalInput(n.startsAt), endsAt: toLocalInput(n.endsAt) })
      }
      ntOpen.value = true
    }
    const bodyBox = ref(null)
    function wrap(before, after = before, sample = 'text') {
      const el = bodyBox.value
      const start = el ? el.selectionStart : nt.body.length
      const end = el ? el.selectionEnd : nt.body.length
      const selected = nt.body.slice(start, end) || sample
      nt.body = nt.body.slice(0, start) + before + selected + after + nt.body.slice(end)
    }
    async function saveNotice() {
      if (!nt.body.trim()) return notify.error('The text is required.')
      const body = {
        title: nt.title.trim(), body: nt.body, direction: nt.direction, maxViews: Number(nt.maxViews || 0), enable: nt.enable,
        startsAt: fromLocalInput(nt.startsAt), endsAt: fromLocalInput(nt.endsAt),
      }
      const ok = await run('notice', async () => { if (ntId.value) await vpnApi.updateNotice(ntId.value, body); else await vpnApi.createNotice(body); await load() }, 'The notice was saved.')
      if (ok) ntOpen.value = false
    }
    async function removeNotice(n) {
      if (!(await confirm({ title: 'Delete notice', message: 'Delete this notice?', confirmText: 'Delete', variant: 'danger' }))) return
      await run('notice', async () => { await vpnApi.removeNotice(n.id); await load() }, 'The notice was deleted.')
    }
    async function toggleNotice(n, value) {
      await run('notice', async () => { await vpnApi.updateNotice(n.id, { enable: value }); await load() })
    }
    const snippet = (text) => (text.length > 90 ? text.slice(0, 90) + '…' : text).replace(/\n/g, ' ')
    const when = (ts) => (ts ? new Date(ts * 1000).toLocaleString() : '')

    onMounted(load)
    return {
      tab, tabs, loaded, configs, notices, settings, busy, saveSettings, appAddress, COUNTRIES, flagOf,
      cfgOpen, cfgId, cfg, openConfig, saveConfig, removeConfig, toggleConfig, move, headerBytes, switchHeaderFormat, headerBox, insertInHeader,
      ntOpen, ntId, nt, openNotice, saveNotice, removeNotice, toggleNotice, preview, wrap, bodyBox, snippet, when,
    }
  },
  template: `
  <div class="row"><div class="grid-margin"><div class="card"><div class="card-body">
    <PageHeader title="VPN app">
      <button v-if="tab === 'configs'" class="btn btn-dark btn-sm fs-6" @click="openConfig()">+ Add server</button>
      <button v-if="tab === 'notices'" class="btn btn-dark btn-sm fs-6" @click="openNotice()">+ New notice</button>
    </PageHeader>
    <p class="card-description">What your customers' VPN app receives after it signs in with the username and password of a user. The app asks again from time to time and applies only what changed.</p>
    <AppTabs v-model="tab" :tabs="tabs">

      <div v-if="tab === 'configs'" class="table-responsive">
        <table class="table table-hover">
          <thead><tr><th width="1%"></th><th>Name</th><th>Address</th><th>Protocols</th><th>Tunnels</th><th>Header</th><th width="1%">On</th><th width="1%"></th><th width="1%"></th></tr></thead>
          <tbody>
            <tr v-for="(c, i) in configs" :key="c.id" :class="{ 'text-muted': !c.enable }">
              <td class="text-nowrap">
                <a class="fa fa-chevron-up cursor-pointer me-2" :class="{ invisible: i === 0 }" title="Move up" @click="move(i, -1)"></a>
                <a class="fa fa-chevron-down cursor-pointer" :class="{ invisible: i === configs.length - 1 }" title="Move down" @click="move(i, 1)"></a>
              </td>
              <td><span :title="c.country">{{ flagOf(c.country) }}</span> {{ c.name }}<small v-if="c.country" class="text-muted ms-1">{{ c.country }}</small></td>
              <td>{{ c.host }}:{{ c.port }}<small v-if="c.sni" class="d-block text-muted">Host/SNI {{ c.sni }}</small></td>
              <td><span class="badge bg-secondary me-1">{{ c.protocol.toUpperCase() }}</span><span v-if="c.udpOverTcp" class="badge bg-info" title="UDP over TCP">UoT</span></td>
              <td>{{ c.minTunnels }} – {{ c.maxTunnels }}</td>
              <td>{{ c.headerSize ? c.headerSize + ' B' : '—' }}</td>
              <td><SwitchToggle :model-value="c.enable" @update:model-value="toggleConfig(c, $event)" /></td>
              <td class="text-center"><a class="fa fa-lg fa-trash cursor-pointer" title="Delete" @click="removeConfig(c)"></a></td>
              <td class="text-center"><a class="fa fa-lg fa-edit cursor-pointer" title="Edit" @click="openConfig(c)"></a></td>
            </tr>
            <tr v-if="loaded && !configs.length"><td colspan="9" class="text-center text-muted py-4">No servers yet. The app shows them in this order.</td></tr>
          </tbody>
        </table>
      </div>

      <div v-if="tab === 'notices'" class="table-responsive">
        <table class="table table-hover">
          <thead><tr><th>Notice</th><th>Shown</th><th>Window</th><th>Seen by</th><th width="1%">On</th><th width="1%"></th><th width="1%"></th></tr></thead>
          <tbody>
            <tr v-for="n in notices" :key="n.id" :class="{ 'text-muted': !n.enable }">
              <td><b v-if="n.title">{{ n.title }}</b><small class="d-block">{{ snippet(n.body) }}</small></td>
              <td>{{ n.maxViews ? n.maxViews + ' times per user' : 'every time' }}</td>
              <td><small>{{ n.startsAt ? 'from ' + when(n.startsAt) : '' }}<br v-if="n.startsAt && n.endsAt" />{{ n.endsAt ? 'until ' + when(n.endsAt) : (n.startsAt ? '' : 'always') }}</small></td>
              <td>{{ n.viewers }} users</td>
              <td><SwitchToggle :model-value="n.enable" @update:model-value="toggleNotice(n, $event)" /></td>
              <td class="text-center"><a class="fa fa-lg fa-trash cursor-pointer" title="Delete" @click="removeNotice(n)"></a></td>
              <td class="text-center"><a class="fa fa-lg fa-edit cursor-pointer" title="Edit" @click="openNotice(n)"></a></td>
            </tr>
            <tr v-if="loaded && !notices.length"><td colspan="7" class="text-center text-muted py-4">No notices yet.</td></tr>
          </tbody>
        </table>
      </div>

      <form v-if="tab === 'settings'" class="forms-sample" @submit.prevent="saveSettings">
        <div class="col-lg-6 px-0">
          <div class="form-group"><label>Address for the app<HelpTip text="The address of the user portal of your panel works in the app too." /></label><input :value="appAddress" class="form-control" readonly /><small class="text-muted">Your customers type this address with their username and password in the app.</small></div>
          <div class="form-group"><label>DNS server<HelpTip text="Optional. An IPv4 or IPv6 address that the tunnel uses for its DNS queries. Empty: the app decides." /></label><input v-model="settings.dns" class="form-control" placeholder="e.g. 1.1.1.1" maxlength="45" /></div>
          <div class="form-group"><label>Refresh interval in minutes<HelpTip text="How often the app asks the server for changes while it is open. Between 5 and 1440." /></label><input v-model.number="settings.refreshMinutes" type="number" min="5" max="1440" class="form-control" /><small class="text-muted">Default: 30</small></div>
          <div class="form-group"><label>Reconnect delay after a disconnect, in seconds<HelpTip text="When a user is disconnected from the server (a session is closed, or another device takes its place), the app waits this long before it connects again. Between 1 and 3600." /></label><input v-model.number="settings.reconnectDelaySeconds" type="number" min="1" max="3600" class="form-control" /><small class="text-muted">Default: 15</small></div>
        </div>
        <BaseButton type="submit" :loading="busy.settings">Save</BaseButton>
      </form>
    </AppTabs>
  </div></div></div></div>

  <AppModal v-model="cfgOpen" :title="cfgId ? 'Edit server' : 'Add a server'" size="wide" static-backdrop>
    <form @submit.prevent="saveConfig" class="compact-form">
      <div class="row">
        <div class="col-12 col-md-6 form-group"><label>Name</label><input v-model="cfg.name" class="form-control" maxlength="64" /></div>
        <div class="col-12 col-md-6 form-group"><label>Country<HelpTip text="The app shows the flag of this country next to the name." /></label>
          <select v-model="cfg.country" class="form-select"><option value="">— none —</option><option v-for="(name, code) in COUNTRIES" :key="code" :value="code">{{ flagOf(code) }} {{ code }} · {{ name }}</option></select></div>
      </div>
      <div class="row">
        <div class="col-8 form-group"><label>Host</label><input v-model="cfg.host" class="form-control" maxlength="253" placeholder="vpn.example.com or an IP address" /></div>
        <div class="col-4 form-group"><label>Port</label><input v-model.number="cfg.port" type="number" min="1" max="65535" class="form-control" /></div>
      </div>
      <div class="row">
        <div class="col-12 col-md-4 form-group"><label>Protocol</label>
          <div><label class="me-3"><input type="radio" value="tcp" v-model="cfg.protocol" /> TCP</label><label><input type="radio" value="tls" v-model="cfg.protocol" /> TLS</label></div></div>
        <div class="col-12 col-md-8 form-group"><label>Host / SNI<HelpTip text="Optional. The domain name the app puts in the TLS handshake (SNI) when the protocol is TLS, and what [host] in the header becomes, with TCP as well as with TLS. Empty: the host of the server above is used." /></label><input v-model="cfg.sni" class="form-control" maxlength="253" placeholder="empty = the host above" /></div>
      </div>
      <div class="row">
        <div class="col-6 col-md-3 form-group"><label>Min tunnels</label><input v-model.number="cfg.minTunnels" type="number" min="1" max="64" class="form-control" /></div>
        <div class="col-6 col-md-3 form-group"><label>Max tunnels</label><input v-model.number="cfg.maxTunnels" type="number" min="1" max="64" class="form-control" /></div>
        <div class="col-6 col-md-3 form-group"><label>UDP over TCP</label><div><SwitchToggle v-model="cfg.udpOverTcp" /></div></div>
        <div class="col-6 col-md-3 form-group"><label>Enabled</label><div><SwitchToggle v-model="cfg.enable" /></div></div>
      </div>
      <div class="form-group">
        <label>Header<HelpTip>The first packet the app sends after it connected; the server answers it. Empty: nothing is sent.
In the text the server replaces [crlf] by a line break (CR LF) and [host] by the Host / SNI name (the host of the server when that is empty), before the app receives it. Any byte can be written as \\xHH, and the Hex mode takes pairs of hexadecimal digits for binary packets.</HelpTip></label>
        <div class="mb-1">
          <button type="button" class="btn btn-sm me-1" :class="cfg.headerFormat === 'text' ? 'btn-dark' : 'btn-outline-secondary'" @click="switchHeaderFormat('text')">Text</button>
          <button type="button" class="btn btn-sm" :class="cfg.headerFormat === 'hex' ? 'btn-dark' : 'btn-outline-secondary'" @click="switchHeaderFormat('hex')">Hex (binary)</button>
          <template v-if="cfg.headerFormat === 'text'">
            <button type="button" class="btn btn-sm btn-outline-secondary ms-2 me-1" title="Insert a line break" @click="insertInHeader('[crlf]')">[crlf]</button>
            <button type="button" class="btn btn-sm btn-outline-secondary" title="Insert the Host / SNI name" @click="insertInHeader('[host]')">[host]</button>
          </template>
          <small class="text-muted ms-2">about {{ headerBytes }} bytes, at most 4096</small>
        </div>
        <textarea ref="headerBox" v-model="cfg.headerValue" rows="4" class="form-control" style="font-family: monospace" spellcheck="false"
          :placeholder="cfg.headerFormat === 'text' ? 'GET / HTTP/1.1[crlf]Host: [host][crlf][crlf]' : '16 03 01 00 f4 ...'"></textarea>
      </div>
      <button type="submit" hidden></button>
    </form>
    <template #footer="{ close }">
      <BaseButton variant="secondary" @click="close">Cancel</BaseButton>
      <BaseButton :loading="busy.config" @click="saveConfig">{{ cfgId ? 'Save' : 'Add' }}</BaseButton>
    </template>
  </AppModal>

  <AppModal v-model="ntOpen" :title="ntId ? 'Edit notice' : 'New notice'" size="wide" static-backdrop>
    <form @submit.prevent="saveNotice" class="compact-form">
      <div class="form-group"><label>Title</label><input v-model="nt.title" class="form-control" maxlength="128" /></div>
      <div class="form-group">
        <label>Text<HelpTip text="Emoji can be typed or pasted. Links are written as [text](https://...); tg:// and mailto: links work too." /></label>
        <div class="mb-1">
          <button type="button" class="btn btn-sm btn-outline-secondary me-1" title="Bold" @click="wrap('**')"><b>B</b></button>
          <button type="button" class="btn btn-sm btn-outline-secondary me-1" title="Italic" @click="wrap('*')"><i>I</i></button>
          <button type="button" class="btn btn-sm btn-outline-secondary me-1" title="Strike" @click="wrap('~~')"><s>S</s></button>
          <button type="button" class="btn btn-sm btn-outline-secondary me-1" title="Heading" @click="wrap('## ', '', 'Title')">H</button>
          <button type="button" class="btn btn-sm btn-outline-secondary me-1" title="List" @click="wrap('- ', '', 'item')">• List</button>
          <button type="button" class="btn btn-sm btn-outline-secondary" title="Link" @click="wrap('[', '](https://)', 'link text')"><i class="fa fa-link"></i></button>
        </div>
        <textarea ref="bodyBox" v-model="nt.body" rows="7" class="form-control" maxlength="16000" :dir="nt.direction"></textarea>
        
      </div>
      <div class="form-group"><label>Preview</label><div class="border rounded p-2 notice-preview" :dir="nt.direction" v-html="preview"></div></div>
      <div class="row">
        <div class="col-6 col-md-3 form-group"><label>Direction</label><select v-model="nt.direction" class="form-select"><option value="auto">Auto</option><option value="rtl">Right to left</option><option value="ltr">Left to right</option></select></div>
        <div class="col-6 col-md-3 form-group"><label>Show to each user<HelpTip text="How many times the notice is shown to one user. 0: every time until you remove or disable it." /></label><input v-model.number="nt.maxViews" type="number" min="0" max="1000" class="form-control" /></div>
        <div class="col-6 col-md-3 form-group"><label>From</label><input v-model="nt.startsAt" type="datetime-local" class="form-control" /></div>
        <div class="col-6 col-md-3 form-group"><label>Until</label><input v-model="nt.endsAt" type="datetime-local" class="form-control" /></div>
      </div>
      <div class="form-group"><label class="me-2">Enabled</label><SwitchToggle v-model="nt.enable" /></div>
      <small v-if="ntId" class="text-muted">Changing the text, the title or the number of views shows the notice to everybody again.</small>
      <button type="submit" hidden></button>
    </form>
    <template #footer="{ close }">
      <BaseButton variant="secondary" @click="close">Cancel</BaseButton>
      <BaseButton :loading="busy.notice" @click="saveNotice">{{ ntId ? 'Save' : 'Create' }}</BaseButton>
    </template>
  </AppModal>
  `,
}
