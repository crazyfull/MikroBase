import { onMounted, reactive, ref } from '../../res/vue.esm-browser.prod.js'
import PageHeader from '../components/ui/PageHeader.js'
import AppModal from '../components/ui/AppModal.js'
import BaseButton from '../components/ui/BaseButton.js'
import SwitchToggle from '../components/ui/SwitchToggle.js'
import { ownersApi } from '../api/index.js'
import { useConfirm } from '../composables/useConfirm.js'
import { useNotify, errorMessage } from '../composables/useNotify.js'

export default {
  name: 'OwnersView',
  components: { PageHeader, AppModal, BaseButton, SwitchToggle },
  setup() {
    const notify = useNotify()
    const { confirm } = useConfirm()
    const owners = ref([])
    const modal = ref('') // create | edit | password | sites
    const target = ref(null)
    const saving = ref(false)
    const form = reactive({ username: '', name: '', password: '', enable: true, panelHost: '', panelPath: '', portalHost: '', portalPath: '' })

    async function load() {
      try { owners.value = await ownersApi.list() } catch (e) { notify.error(errorMessage(e)) }
    }
    function open(kind, o = null) {
      target.value = o
      Object.assign(form, { username: '', name: o?.name ?? '', password: '', enable: o?.enable ?? true, panelHost: o?.panelHost ?? '', panelPath: o?.panelPath ?? '', portalHost: o?.portalHost ?? '', portalPath: o?.portalPath ?? '' })
      modal.value = kind
    }
    async function save() {
      saving.value = true
      try {
        const o = target.value
        if (modal.value === 'create') await ownersApi.create({ username: form.username.trim(), name: form.name.trim() || form.username.trim(), password: form.password })
        else if (modal.value === 'edit') await ownersApi.update(o.id, { name: form.name.trim(), enable: o.isMain ? true : form.enable })
        else if (modal.value === 'password') await ownersApi.setPassword(o.id, form.password)
        else await ownersApi.saveSites(o.id, { panelHost: form.panelHost, panelPath: form.panelPath, portalHost: form.portalHost, portalPath: form.portalPath })
        notify.success('Saved.')
        modal.value = ''
        await load()
      } catch (e) {
        notify.error(errorMessage(e))
      } finally {
        saving.value = false
      }
    }
    async function remove(o) {
      if (!(await confirm({ title: 'Permanently delete owner', message: `Delete "${o.username}" with ALL its users, profiles and routers?`, confirmText: 'Delete', variant: 'danger' }))) return
      try { await ownersApi.remove(o.id); notify.success(`The owner ${o.username} was deleted.`); await load() } catch (e) { notify.error(errorMessage(e)) }
    }
    const addr = (host, path) => (host || path ? (host || location.hostname) + (path || '') + '/' : '—')
    onMounted(load)
    return { owners, modal, target, saving, form, open, save, remove, addr }
  },
  template: `
  <div class="row"><div class="grid-margin"><div class="card"><div class="card-body">
    <PageHeader title="Owners"><button class="btn btn-dark btn-sm fs-6" @click="open('create')">+ Create Owner</button></PageHeader>
    <div class="table-responsive">
      <table class="table table-hover">
        <thead><tr><th>Username</th><th>Name</th><th>Panel address</th><th>Portal address</th><th>State</th><th width="2%"></th><th width="2%"></th><th width="2%"></th><th width="2%"></th><th width="2%"></th></tr></thead>
        <tbody>
          <tr v-for="o in owners" :key="o.id">
            <td>{{ o.username }} <span v-if="o.isMain" class="badge badge-info ms-1">main</span></td>
            <td>{{ o.name }}</td>
            <td>{{ addr(o.panelHost, o.panelPath) }}</td><td>{{ addr(o.portalHost, o.portalPath) }}</td>
            <td><span class="badge" :class="o.enable ? 'badge-success' : 'badge-secondary'">{{ o.enable ? 'enabled' : 'disabled' }}</span></td>
            <td class="text-center"><a class="fa fa-lg fa-globe cursor-pointer" title="Addresses" @click="open('sites', o)"></a></td>
            <td class="text-center"><a class="fa fa-lg fa-key cursor-pointer" title="Password" @click="open('password', o)"></a></td>
            <td class="text-center"><a class="fa fa-lg fa-edit cursor-pointer" title="Edit" @click="open('edit', o)"></a></td>
            <td class="text-center"><a v-if="!o.isMain" class="fa fa-lg fa-trash cursor-pointer" title="Delete" @click="remove(o)"></a></td>
          </tr>
        </tbody>
      </table>
    </div>
  </div></div></div></div>

  <AppModal :model-value="!!modal" :title="modal === 'create' ? 'Create a new owner' : modal === 'password' ? 'New password for ' + target?.username : modal === 'sites' ? 'Addresses of ' + target?.username : 'Edit ' + target?.username" static-backdrop @update:model-value="(v) => !v && (modal = '')">
    <form @submit.prevent="save">
      <template v-if="modal === 'create'">
        <div class="form-group"><label>Username</label><input v-model="form.username" class="form-control" autocomplete="off" /></div>
        <div class="form-group"><label>Name</label><input v-model="form.name" class="form-control" /></div>
        <div class="form-group"><label>Password (min 6)</label><input v-model="form.password" type="password" class="form-control" autocomplete="new-password" /></div>
      </template>
      <template v-else-if="modal === 'edit'">
        <div class="form-group"><label>Name</label><input v-model="form.name" class="form-control" /></div>
        <div v-if="target && !target.isMain" class="form-group"><label>Enable</label> <SwitchToggle v-model="form.enable" /></div>
      </template>
      <template v-else-if="modal === 'password'">
        <div class="form-group"><label>Password (min 6)</label><input v-model="form.password" type="password" class="form-control" autocomplete="new-password" /></div>
      </template>
      <template v-else-if="modal === 'sites'">
        <h6>Owner panel</h6>
        <div class="form-group"><label>Domain or sub-domain</label><input v-model="form.panelHost" class="form-control" placeholder="panel.myshop.com" /></div>
        <div class="form-group"><label>Path</label><input v-model="form.panelPath" class="form-control" placeholder="/manage" /></div>
        <h6 class="mt-3">User portal</h6>
        <div class="form-group"><label>Domain or sub-domain</label><input v-model="form.portalHost" class="form-control" placeholder="my.myshop.com" /></div>
        <div class="form-group"><label>Path</label><input v-model="form.portalPath" class="form-control" placeholder="/account" /></div>
      </template>
      <button type="submit" hidden></button>
    </form>
    <template #footer>
      <BaseButton variant="secondary" @click="modal = ''">Cancel</BaseButton>
      <BaseButton :loading="saving" @click="save">Save</BaseButton>
    </template>
  </AppModal>
  `,
}
