import { computed } from '../../../res/vue.esm-browser.prod.js'

// Plain SVG donut. Colours come from the theme's own text-* classes (stroke="currentColor"),
// so there is no hard-coded colour here.
export default {
  name: 'DonutChart',
  props: { segments: { type: Array, required: true } }, // [{ label, value, tone }]  tone = success | danger | warning | secondary ...
  setup(props) {
    const total = computed(() => props.segments.reduce((a, s) => a + s.value, 0))
    const arcs = computed(() => {
      let offset = 25 // start at 12 o'clock
      return props.segments.map((s) => {
        const pct = total.value ? (s.value / total.value) * 100 : 0
        const arc = { tone: s.tone, dash: pct + ' ' + (100 - pct), offset }
        offset -= pct
        return arc
      })
    })
    return { total, arcs }
  },
  template: `
    <div class="d-flex align-items-center justify-content-center">
      <svg viewBox="0 0 42 42" width="220" height="220" class="mw-100">
        <circle class="text-dark" cx="21" cy="21" r="15.9155" fill="none" stroke="currentColor" stroke-width="5"></circle>
        <circle v-for="(a, i) in arcs" :key="i" :class="'text-' + a.tone" cx="21" cy="21" r="15.9155" fill="none" stroke="currentColor" stroke-width="5" :stroke-dasharray="a.dash" :stroke-dashoffset="a.offset"></circle>
        <text class="text-light" x="21" y="22.5" text-anchor="middle" fill="currentColor" font-size="5" font-weight="600">{{ total }}</text>
      </svg>
    </div>
  `,
}
