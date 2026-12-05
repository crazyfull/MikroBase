export default {
  name: 'RefreshButton',
  props: { spinning: { type: Boolean, default: false }, left: { type: Number, default: 0 } },
  emits: ['click'],
  template: `
  <button type="button" class="btn btn-sm btn-outline-secondary" :disabled="spinning" title="Refresh now (the page also refreshes by itself)" @click="$emit('click')">
    <i class="fa fa-refresh" :class="{ 'fa-spin': spinning }"></i>
    <span class="ms-2 refresh-left">{{ spinning ? '…' : left + 's' }}</span>
  </button>
  `,
}
