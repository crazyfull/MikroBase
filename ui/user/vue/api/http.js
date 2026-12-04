// The JSON API of MikroBase. Every URL is relative to the page, so the panel works under any path prefix.
// Answers look like { ok: true, data } or { ok: false, error }.
export class ApiError extends Error {
  constructor(message, status = 0, data = null) {
    super(message)
    this.name = 'ApiError'
    this.status = status
    this.data = data
  }
}

let unauthorizedHandler = null
export function setUnauthorizedHandler(fn) {
  unauthorizedHandler = fn
}

export async function request(method, path, body, query) {
  let url = String(path).replace(/^\//, '')
  if (query) {
    const qs = new URLSearchParams(Object.entries(query).filter(([, v]) => v !== undefined && v !== null && v !== ''))
    if ([...qs].length) url += '?' + qs
  }
  const init = { method, credentials: 'same-origin', headers: {} }
  if (body !== undefined) {
    init.headers['Content-Type'] = 'application/json'
    init.body = JSON.stringify(body)
  }
  let res
  try {
    res = await fetch(url, init)
  } catch {
    throw new ApiError('Cannot reach the server. Check your connection.')
  }
  let json = null
  try {
    json = await res.json()
  } catch { /* not JSON */ }
  if (res.status === 401 && path !== 'api/login' && path !== 'api/me' && unauthorizedHandler) unauthorizedHandler()
  if (!res.ok || !json || json.ok === false) throw new ApiError((json && json.error) || `Error ${res.status}`, res.status, json)
  return json.data
}

export const http = {
  get: (path, query) => request('GET', path, undefined, query),
  post: (path, body) => request('POST', path, body ?? {}),
  put: (path, body) => request('PUT', path, body ?? {}),
  del: (path) => request('DELETE', path),
}
