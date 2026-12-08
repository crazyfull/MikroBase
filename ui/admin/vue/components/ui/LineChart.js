import { computed, ref } from '../../../res/vue.esm-browser.prod.js'

// Plain SVG line chart (no library). Colours come from the theme's text-* classes (stroke="currentColor").
// series: [{ label, tone, values: [number] }]  — every series has one value per entry of `times` (unix seconds).
export default {
  name: 'LineChart',
  props: {
    times: { type: Array, required: true },
    series: { type: Array, required: true },
    format: { type: Function, default: (v) => String(Math.round(v * 10) / 10) },
    max: { type: Number, default: 0 }, // fixed top of the axis (e.g. 100 for percent); 0 = automatic
    height: { type: Number, default: 180 },
  },
  setup(props) {
    const W = 600
    const L = 8, R = 8, T = 8, B = 20
    const hover = ref(-1)
    const top = computed(() => {
      if (props.max > 0) return props.max
      let m = 0
      for (const s of props.series) for (const v of s.values) if (v > m) m = v
      return m > 0 ? m * 1.1 : 1
    })
    const n = computed(() => props.times.length)
    const x = (i) => (n.value <= 1 ? W / 2 : L + (i * (W - L - R)) / (n.value - 1))
    const y = (v) => T + (props.height - T - B) * (1 - Math.min(v, top.value) / top.value)
    const paths = computed(() =>
      props.series.map((s) => ({
        tone: s.tone,
        d: s.values.map((v, i) => (i ? 'L' : 'M') + x(i).toFixed(1) + ' ' + y(v).toFixed(1)).join(' '),
      })),
    )
    const grid = computed(() => [0, 0.25, 0.5, 0.75, 1].map((f) => ({ y: y(top.value * f), label: props.format(top.value * f) })))
    const span = computed(() => (n.value > 1 ? props.times[n.value - 1] - props.times[0] : 0))
    const timeLabel = (t) => {
      const d = new Date(t * 1000)
      const hm = d.toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' })
      return span.value > 86400 ? d.toLocaleDateString([], { month: 'short', day: 'numeric' }) + ' ' + hm : hm
    }
    const ticks = computed(() => {
      const out = []
      const count = Math.min(5, n.value)
      for (let k = 0; k < count; k++) {
        const i = count === 1 ? 0 : Math.round((k * (n.value - 1)) / (count - 1))
        out.push({ x: x(i), label: timeLabel(props.times[i]), anchor: k === 0 ? 'start' : k === count - 1 ? 'end' : 'middle' })
      }
      return out
    })
    function move(e) {
      if (n.value < 1) return
      const r = e.currentTarget.getBoundingClientRect()
      const px = ((e.clientX - r.left) / r.width) * W
      hover.value = Math.max(0, Math.min(n.value - 1, Math.round(((px - L) / (W - L - R)) * (n.value - 1))))
    }
    const tip = computed(() => (hover.value < 0 || hover.value >= n.value ? null : { x: x(hover.value), time: timeLabel(props.times[hover.value]), rows: props.series.map((s) => ({ label: s.label, tone: s.tone, value: props.format(s.values[hover.value] ?? 0) })) }))
    return { W, L, R, T, B, hover, paths, grid, ticks, move, tip, n }
  },
  template: `
    <div>
      <div class="small text-muted mb-1" style="min-height:1.4em">
        <template v-if="tip"><b>{{ tip.time }}</b><span v-for="r in tip.rows" :key="r.label" class="ms-3"><i class="fa fa-circle me-1" :class="'text-' + r.tone"></i>{{ r.label }}: {{ r.value }}</span></template>
        <span v-else-if="n === 0">No data yet.</span>
      </div>
      <svg :viewBox="'0 0 ' + W + ' ' + height" width="100%" :height="height" preserveAspectRatio="none" style="display:block" @mousemove="move" @mouseleave="hover = -1">
        <g class="text-muted" opacity="0.35"><line v-for="g in grid" :key="g.y" :x1="L" :x2="W - R" :y1="g.y" :y2="g.y" stroke="currentColor" stroke-width="0.5" /></g>
        <path v-for="(p, i) in paths" :key="i" :class="'text-' + p.tone" :d="p.d" fill="none" stroke="currentColor" stroke-width="1.6" vector-effect="non-scaling-stroke" stroke-linejoin="round" />
        <line v-if="tip" class="text-muted" :x1="tip.x" :x2="tip.x" :y1="T" :y2="height - B" stroke="currentColor" stroke-width="0.8" vector-effect="non-scaling-stroke" />
      </svg>
      <div class="d-flex justify-content-between small text-muted"><span v-for="t in ticks" :key="t.x">{{ t.label }}</span></div>
      <div class="d-flex flex-wrap gap-3 small text-muted mt-1"><span v-for="s in series" :key="s.label"><i class="fa fa-circle me-1" :class="'text-' + s.tone"></i>{{ s.label }}</span></div>
      <div class="small text-muted text-end" v-if="grid.length">max {{ grid[grid.length - 1].label }}</div>
    </div>
  `,
}
