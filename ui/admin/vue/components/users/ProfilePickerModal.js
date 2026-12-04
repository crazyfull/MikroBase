import { ref, watch } from '../../../res/vue.esm-browser.prod.js'
import AppModal from '../ui/AppModal.js'
import BaseButton from '../ui/BaseButton.js'
import { useCatalogStore } from '../../stores/catalog.js'

export default {
  name: 'ProfilePickerModal',
  components: { AppModal, BaseButton },
  props: {
    title: { type: String, required: true },
    message: { type: String, default: '' },
    confirmText: { type: String, default: 'OK' },
    confirmVariant: { type: String, default: 'primary' },
    busy: Boolean,
  },
  emits: ['confirm', 'close'],
  setup(props, { emit }) {
    const catalog = useCatalogStore()
    const open = ref(true)
    const profileId = ref(catalog.profiles[0]?.id ?? 0)
    watch(() => catalog.profiles, (list) => { if (!profileId.value) profileId.value = list[0]?.id ?? 0 })
    return { emit, catalog, open, profileId }
  },
  template: `
  <AppModal v-model="open" :title="title" size="sm" static-backdrop @closed="emit('close')">
    <p v-if="message" class="text-danger mb-3">{{ message }}</p>
    <select v-model.number="profileId" class="form-select">
      <option v-for="p in catalog.profiles" :key="p.id" :value="p.id">{{ p.name }}</option>
    </select>
    <template #footer="{ close }">
      <BaseButton variant="secondary" @click="close">Cancel</BaseButton>
      <BaseButton :variant="confirmVariant" :loading="busy" :disabled="!profileId" @click="emit('confirm', profileId)">{{ confirmText }}</BaseButton>
    </template>
  </AppModal>
  `,
}
