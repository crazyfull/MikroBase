// Generated from the Vue SFC layout: one component per file, no build step needed.


export default {
  name: 'AppTabs',
  props: {
  tabs: { type: Array, required: true }, // [{ key, label }]
  modelValue: { type: String, required: true },
},
  emits: ['update:modelValue'],
  setup(props, { emit }) {


    return { emit }
  },
  template: `
  <ul class="nav nav-tabs flex-wrap" role="tablist" style="overflow:visible">
    <li v-for="t in tabs" :key="t.key" class="nav-item" role="presentation">
      <a class="nav-link" :class="{ active: modelValue === t.key }" href="#" role="tab" @click.prevent="emit('update:modelValue', t.key)">{{ t.label }}</a>
    </li>
  </ul>
  <div class="pt-3"><slot /></div>
  `,
}
