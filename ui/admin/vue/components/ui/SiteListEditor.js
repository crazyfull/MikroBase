// The addresses (domain + path) of a panel and of a user portal. An owner may have several of each:
// a domain can change, and the old ones keep working until they are removed here.
// v-model: [{ kind: 'panel' | 'portal', host, path }]
export default {
  name: 'SiteListEditor',
  props: { modelValue: { type: Array, default: () => [] } },
  emits: ['update:modelValue'],
  setup(props, { emit }) {
    const kinds = [
      { kind: 'panel', title: 'Panel', hostHint: 'panel.myshop.com (empty = any domain)', pathHint: '/manage (empty = the root)', fallbackPath: '' },
      { kind: 'portal', title: 'User portal', hostHint: 'my.myshop.com', pathHint: '/account', fallbackPath: '/portal' },
    ]
    const rows = (kind) => props.modelValue.map((s, index) => ({ s, index })).filter((r) => r.s.kind === kind)
    const change = (index, field, value) => emit('update:modelValue', props.modelValue.map((s, i) => (i === index ? { ...s, [field]: value } : s)))
    const add = (kind) => emit('update:modelValue', [...props.modelValue, { kind, host: '', path: '' }])
    const remove = (index) => emit('update:modelValue', props.modelValue.filter((_, i) => i !== index))
    // a portal on its own domain sits at the root of it; only the default portal (any domain) lives at /portal
    const preview = (s, fallbackPath) => `${s.host || location.hostname}${s.path || (s.host ? '' : fallbackPath)}/`
    return { kinds, rows, change, add, remove, preview }
  },
  template: `
  <div>
    <div v-for="k in kinds" :key="k.kind" class="mb-4">
      <h6>{{ k.title }}</h6>
      <p v-if="!rows(k.kind).length" class="text-muted small mb-2">No address: the default one of the server is used<span v-if="k.fallbackPath"> ({{ k.fallbackPath }})</span>.</p>
      <div v-for="r in rows(k.kind)" :key="r.index" class="site-row mb-2">
        <div class="row g-2 align-items-center">
          <div class="col-12 col-md-6"><input :value="r.s.host" class="form-control" :placeholder="k.hostHint" @input="change(r.index, 'host', $event.target.value)" /></div>
          <div class="col-9 col-md-4"><input :value="r.s.path" class="form-control" :placeholder="k.pathHint" @input="change(r.index, 'path', $event.target.value)" /></div>
          <div class="col-3 col-md-2 text-end"><a class="fa fa-lg fa-trash cursor-pointer" title="Remove this address" @click="remove(r.index)"></a></div>
        </div>
        <small class="text-muted">{{ preview(r.s, k.fallbackPath) }}</small>
      </div>
      <button type="button" class="btn btn-sm btn-outline-secondary" @click="add(k.kind)"><i class="fa fa-plus me-1"></i>Add a domain</button>
    </div>
  </div>`,
}
