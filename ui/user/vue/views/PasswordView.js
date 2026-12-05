import { reactive, ref } from '../../res/vue.esm-browser.prod.js'
import BaseButton from '../components/ui/BaseButton.js'
import { portalApi } from '../api/index.js'
import { useAuthStore } from '../stores/auth.js'
import { useNotify, errorMessage } from '../composables/useNotify.js'

export default {
  name: 'PasswordView',
  components: { BaseButton },
  setup() {
    const auth = useAuthStore()
    const notify = useNotify()
    const pw = reactive({ current: '', new: '', confirm: '' })
    const busy = ref(false)
    async function save() {
      if (pw.new !== pw.confirm) return notify.error('Passwords are not equal.')
      if (pw.new.length < 4) return notify.error('The new password must be at least 4 characters.')
      busy.value = true
      try {
        await portalApi.changePassword(pw.current, pw.new)
        notify.success('Password changed successfully.')
        Object.assign(pw, { current: '', new: '', confirm: '' })
      } catch (e) {
        notify.error(errorMessage(e))
      } finally {
        busy.value = false
      }
    }
    return { auth, pw, busy, save }
  },
  template: `
  <div class="card"><div class="card-body">
    <form class="forms-sample" @submit.prevent="save">
      <h4>Change Password</h4>
      <p class="card-description">The password of "{{ auth.me?.username }}" will be changed.</p>
      <hr />
      <div class="col-lg-6 px-0">
        <div class="form-group"><label>Current password</label><input v-model="pw.current" type="password" class="form-control" autocomplete="current-password" /></div>
        <div class="form-group"><label>New password</label><input v-model="pw.new" type="password" class="form-control" autocomplete="new-password" /></div>
        <div class="form-group"><label>Confirm password</label><input v-model="pw.confirm" type="password" class="form-control" autocomplete="new-password" /></div>
      </div>
      <BaseButton type="submit" :loading="busy">Save</BaseButton>
    </form>
  </div></div>
  `,
}
