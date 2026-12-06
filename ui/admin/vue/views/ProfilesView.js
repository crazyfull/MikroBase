import { computed, onMounted, reactive, ref } from '../../res/vue.esm-browser.prod.js'
import PageHeader from '../components/ui/PageHeader.js'
import AppModal from '../components/ui/AppModal.js'
import BaseButton from '../components/ui/BaseButton.js'
import { profilesApi } from '../api/index.js'
import { useCatalogStore } from '../stores/catalog.js'
import { useConfirm } from '../composables/useConfirm.js'
import { useNotify, errorMessage } from '../composables/useNotify.js'
import { formatBytes, formatDuration, joinBytes, splitBytes } from '../utils/format.js'
import { isValidRate } from '../utils/validators.js'

const DAY = 86400
const emptyForm = () => ({
  name: '', nameForUsers: '', validity: 30, validityUnit: 'days', startWith: 'first-auth',
  dl: { value: 0, unit: 'GB' }, ul: { value: 0, unit: 'GB' }, total: { value: 0, unit: 'GB' },
  rateUpload: '', rateDownload: '',
})

export default {
  name: 'ProfilesView',
  components: { PageHeader, AppModal, BaseButton },
  setup() {
    const catalog = useCatalogStore()
    const notify = useNotify()
    const { confirm } = useConfirm()
    const modalOpen = ref(false)
    const editingId = ref(null)
    const saving = ref(false)
    const form = reactive(emptyForm())
    const loaded = ref(false)

    async function load() {
      try {
        await catalog.loadProfiles(true)
      } catch (e) {
        notify.error(errorMessage(e))
      } finally {
        loaded.value = true
      }
    }

    function openCreate() {
      Object.assign(form, emptyForm())
      editingId.value = null
      modalOpen.value = true
    }
    function openEdit(p) {
      const days = p.validitySeconds % DAY === 0
      Object.assign(form, {
        name: p.name, nameForUsers: p.nameForUsers,
        validity: p.validitySeconds ? (days ? p.validitySeconds / DAY : p.validitySeconds / 3600) : 0,
        validityUnit: days ? 'days' : 'hours', startWith: p.startWith,
        dl: splitBytes(p.downloadLimit), ul: splitBytes(p.uploadLimit), total: splitBytes(p.totalLimit),
        rateUpload: p.rateUpload, rateDownload: p.rateDownload,
      })
      editingId.value = p.id
      modalOpen.value = true
    }

    async function save() {
      if (!form.name.trim()) return notify.error('The name is required.')
      if (!isValidRate(form.rateUpload.trim()) || !isValidRate(form.rateDownload.trim())) return notify.error('A speed is a number with an optional k, M or G (for example 512k or 5M).')
      saving.value = true
      try {
        const body = {
          name: form.name.trim(),
          nameForUsers: form.nameForUsers.trim() || form.name.trim(),
          validitySeconds: Math.round(Number(form.validity || 0) * (form.validityUnit === 'days' ? DAY : 3600)),
          startWith: form.startWith,
          downloadLimit: joinBytes(form.dl.value, form.dl.unit),
          uploadLimit: joinBytes(form.ul.value, form.ul.unit),
          totalLimit: joinBytes(form.total.value, form.total.unit),
          rateUpload: form.rateUpload.trim(),
          rateDownload: form.rateDownload.trim(),
        }
        if (editingId.value) await profilesApi.update(editingId.value, body)
        else await profilesApi.create(body)
        notify.success(`The profile ${body.name} was saved.`)
        modalOpen.value = false
        await load()
      } catch (e) {
        notify.error(errorMessage(e))
      } finally {
        saving.value = false
      }
    }

    async function remove(p) {
      if (!(await confirm({ title: 'Permanently delete profile', message: `Are you sure you want to delete "${p.name}"?`, confirmText: 'Delete', variant: 'danger' }))) return
      try {
        await profilesApi.remove(p.id)
        notify.success(`The profile ${p.name} was deleted.`)
        await load()
      } catch (e) {
        notify.error(errorMessage(e))
      }
    }

    const limit = (bytes) => (bytes ? formatBytes(bytes) : 'Unlimited')
    onMounted(load)

    return { catalog, modalOpen, editingId, saving, form, loaded, openCreate, openEdit, save, remove, limit, formatDuration }
  },
  template: `
  <div class="row"><div class="grid-margin"><div class="card"><div class="card-body">
    <PageHeader title="Profiles"><button class="btn btn-dark btn-sm fs-6" @click="openCreate">+ Create Profile</button></PageHeader>
    <div class="table-responsive">
      <table class="table table-hover">
        <thead><tr><th>Name</th><th>Validity</th><th>Starts</th><th>Download</th><th>Upload</th><th>Both</th><th>Speed (up / down)</th><th width="2%"></th><th width="2%"></th></tr></thead>
        <tbody>
          <tr v-for="p in catalog.profiles" :key="p.id">
            <td>{{ p.name }}<small v-if="p.nameForUsers && p.nameForUsers !== p.name" class="d-block text-muted">{{ p.nameForUsers }}</small></td>
            <td>{{ p.validitySeconds ? formatDuration(p.validitySeconds, { parts: 2 }) : 'Never expires' }}</td>
            <td>{{ p.startWith === 'first-auth' ? 'first login' : 'when given' }}</td>
            <td>{{ limit(p.downloadLimit) }}</td><td>{{ limit(p.uploadLimit) }}</td><td>{{ limit(p.totalLimit) }}</td>
            <td>{{ p.rateUpload || '∞' }} / {{ p.rateDownload || '∞' }}</td>
            <td class="text-center"><a class="fa fa-lg fa-trash cursor-pointer" title="Delete" @click="remove(p)"></a></td>
            <td class="text-center"><a class="fa fa-lg fa-edit cursor-pointer" title="Edit" @click="openEdit(p)"></a></td>
          </tr>
          <tr v-if="loaded && !catalog.profiles.length"><td colspan="9" class="text-center text-muted py-4">No profiles yet.</td></tr>
        </tbody>
      </table>
    </div>
  </div></div></div></div>

  <AppModal v-model="modalOpen" :title="editingId ? 'Edit profile' : 'Create a new profile'" size="wide" static-backdrop>
    <form @submit.prevent="save" class="compact-form">
      <div class="row">
        <div class="col-6 form-group"><label>Name</label><input v-model="form.name" class="form-control" maxlength="64" /></div>
        <div class="col-6 form-group"><label>Name for users</label><input v-model="form.nameForUsers" class="form-control" maxlength="64" placeholder="same as the name" /></div>
      </div>
      <div class="row">
        <div class="col-6 col-md-3 form-group"><label>Validity <small class="text-muted">(0 = never)</small></label><input v-model.number="form.validity" type="number" min="0" class="form-control" /></div>
        <div class="col-6 col-md-3 form-group"><label>Unit</label><select v-model="form.validityUnit" class="form-select"><option value="days">days</option><option value="hours">hours</option></select></div>
        <div class="col-12 col-md-6 form-group"><label>Start counting at</label><select v-model="form.startWith" class="form-select"><option value="first-auth">first login</option><option value="assigned">the moment it is given</option></select></div>
      </div>
      <h6 class="mt-1 mb-2">Volume <small class="text-muted">(0 = unlimited)</small></h6>
      <div class="row">
        <div v-for="item in [{ k: 'dl', label: 'Download' }, { k: 'ul', label: 'Upload' }, { k: 'total', label: 'Both' }]" :key="item.k" class="col-4 form-group">
          <label>{{ item.label }}</label>
          <div class="input-group">
            <input v-model.number="form[item.k].value" type="number" min="0" step="any" class="form-control" />
            <select v-model="form[item.k].unit" class="form-select" style="max-width: 76px; padding-left: .5rem"><option value="MB">MB</option><option value="GB">GB</option></select>
          </div>
        </div>
      </div>
      <h6 class="mt-1 mb-2">Speed <small class="text-muted">(empty = unlimited, e.g. 512k or 5M)</small></h6>
      <div class="row">
        <div class="col-6 form-group"><label>Upload speed</label><input v-model="form.rateUpload" class="form-control" placeholder="e.g. 1M" /></div>
        <div class="col-6 form-group"><label>Download speed</label><input v-model="form.rateDownload" class="form-control" placeholder="e.g. 5M" /></div>
      </div>
      <button type="submit" hidden></button>
    </form>
    <template #footer="{ close }">
      <BaseButton variant="secondary" @click="close">Cancel</BaseButton>
      <BaseButton :loading="saving" @click="save">{{ editingId ? 'Save' : 'Create' }}</BaseButton>
    </template>
  </AppModal>
  `,
}
