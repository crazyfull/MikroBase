import { onMounted, ref } from '../../../res/vue.esm-browser.prod.js'
import AppModal from '../ui/AppModal.js'
import BaseButton from '../ui/BaseButton.js'
import UserForm from './UserForm.js'
import { usersApi } from '../../api/index.js'
import { emptyUserForm, userFormPayload, validateUserForm } from '../../composables/useUserForm.js'
import { useNotify, errorMessage } from '../../composables/useNotify.js'

export default {
  name: 'EditUserModal',
  components: { AppModal, BaseButton, UserForm },
  props: { userId: { type: Number, required: true } },
  emits: ['saved', 'close'],
  setup(props, { emit }) {
    const notify = useNotify()
    const open = ref(true)
    const loading = ref(true)
    const saving = ref(false)
    const title = ref('')
    const form = emptyUserForm()
    const errors = ref({})

    onMounted(async () => {
      try {
        const user = await usersApi.get(props.userId)
        title.value = user.username
        Object.assign(form, {
          enabled: user.enable,
          username: user.username,
          password: user.password,
          shared: user.sharedUsers,
          phone: user.phone,
          email: user.email,
          telegram: user.telegram,
          description: user.description,
        })
      } catch (e) {
        notify.error(errorMessage(e))
        open.value = false
      } finally {
        loading.value = false
      }
    })

    async function save() {
      errors.value = validateUserForm(form, 'edit')
      if (Object.keys(errors.value).length) return
      saving.value = true
      try {
        await usersApi.update(props.userId, userFormPayload(form, 'edit'))
        notify.success(`The user ${form.username} was saved.`)
        emit('saved')
        open.value = false
      } catch (e) {
        notify.error(errorMessage(e))
      } finally {
        saving.value = false
      }
    }

    return { emit, open, loading, saving, title, form, errors, save }
  },
  template: `
  <AppModal v-model="open" :title="'Edit user · ' + title" static-backdrop @closed="emit('close')">
    <div v-if="loading" class="text-center py-4"><div class="spinner-border text-warning" role="status"></div></div>
    <UserForm v-else :form="form" :errors="errors" mode="edit" />
    <template #footer="{ close }">
      <BaseButton variant="secondary" @click="close">Cancel</BaseButton>
      <BaseButton :loading="saving" :disabled="loading" @click="save">Save</BaseButton>
    </template>
  </AppModal>
  `,
}
