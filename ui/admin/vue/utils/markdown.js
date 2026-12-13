// The small Markdown subset of the VPN notices (the same subset the app has to understand, see docs/VPN_APP_API.md):
//   # / ## / ### headings, **bold**, *italic* or _italic_, ~~strike~~, `code`, [text](https://link) (http, https, tg, mailto),
//   "- " or "* " lists, "> " quotes, blank line = new paragraph, a single line break stays a line break. Emoji are plain text.
// The HTML is built from escaped text only, so a notice cannot inject markup into the preview.

const esc = (s) => s.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;')

function inline(text) {
  let out = esc(text)
  const codes = []
  out = out.replace(/`([^`]+)`/g, (_, c) => (codes.push(c), `\u0000${codes.length - 1}\u0000`))
  out = out.replace(/\[([^\]]+)\]\(((?:https?:\/\/|tg:\/\/|mailto:)[^\s)]+)\)/g, (_, label, url) => `<a href="${url}" target="_blank" rel="noopener noreferrer">${label}</a>`)
  out = out.replace(/\*\*([^*]+)\*\*/g, '<b>$1</b>').replace(/~~([^~]+)~~/g, '<s>$1</s>')
  out = out.replace(/(^|[^*\w])\*([^*\s][^*]*)\*(?!\*)/g, '$1<i>$2</i>').replace(/(^|[^\w])_([^_\s][^_]*)_(?!\w)/g, '$1<i>$2</i>')
  return out.replace(/\u0000(\d+)\u0000/g, (_, i) => `<code>${codes[Number(i)]}</code>`)
}

export function renderMarkdown(source) {
  const lines = String(source || '').replace(/\r\n?/g, '\n').split('\n')
  const html = []
  let list = false
  let paragraph = []
  const flush = () => { if (paragraph.length) html.push('<p>' + paragraph.join('<br>') + '</p>'); paragraph = [] }
  const closeList = () => { if (list) { html.push('</ul>'); list = false } }
  for (const line of lines) {
    let m
    if (!line.trim()) { flush(); closeList(); continue }
    if ((m = /^(#{1,3})\s+(.*)$/.exec(line))) { flush(); closeList(); html.push(`<h${m[1].length + 3}>${inline(m[2])}</h${m[1].length + 3}>`); continue }
    if ((m = /^[-*]\s+(.*)$/.exec(line))) { flush(); if (!list) { html.push('<ul>'); list = true } html.push('<li>' + inline(m[1]) + '</li>'); continue }
    if ((m = /^>\s?(.*)$/.exec(line))) { flush(); closeList(); html.push('<blockquote>' + inline(m[1]) + '</blockquote>'); continue }
    closeList()
    paragraph.push(inline(line))
  }
  flush(); closeList()
  return html.join('')
}

/** The flag of a two letter country code as emoji ("DE" -> 🇩🇪). Windows shows the two letters instead of a flag. */
export function flagOf(code) {
  const c = String(code || '').toUpperCase()
  if (!/^[A-Z]{2}$/.test(c)) return ''
  return String.fromCodePoint(...[...c].map((ch) => 0x1f1e6 + ch.charCodeAt(0) - 65))
}
