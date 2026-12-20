import { http } from './http.js'

// ---------- auth ----------
export const authApi = {
  async me() {
    return (await http.get('api/me')).owner
  },
  async login(username, password) {
    return (await http.post('api/login', { username, password })).owner
  },
  logout: () => http.post('api/logout'),
  changePassword: (currentPassword, newPassword) => http.post('api/me/password', { currentPassword, newPassword }),
}

// ---------- users ----------
export const usersApi = {
  /** { total, items: [user + profiles[] + online] } */
  list: ({ search = '', limit = 50, offset = 0 } = {}) => http.get('api/users', { search, limit, offset }),
  /** the user with its profiles */
  get: (id) => http.get(`api/users/${id}`),
  sessions: (id, limit = 100) => http.get(`api/users/${id}/sessions`, { limit }),
  create: (body) => http.post('api/users', body),
  update: (id, body) => http.put(`api/users/${id}`, body),
  remove: (id) => http.del(`api/users/${id}`),
  renew: (id, profileId) => http.post(`api/users/${id}/renew`, { profileId }),
  addProfile: (id, profileId) => http.post(`api/users/${id}/profiles`, { profileId }),
  removeProfile: (id, userProfileId) => http.del(`api/users/${id}/profiles/${userProfileId}`),
  disconnect: (id) => http.post(`api/users/${id}/disconnect`),
}

// ---------- profiles / routers / sessions / stats ----------
export const profilesApi = {
  list: () => http.get('api/profiles'),
  create: (body) => http.post('api/profiles', body),
  update: (id, body) => http.put(`api/profiles/${id}`, body),
  remove: (id) => http.del(`api/profiles/${id}`),
}

export const routersApi = {
  list: () => http.get('api/routers'),
  create: (body) => http.post('api/routers', body),
  update: (id, body) => http.put(`api/routers/${id}`, body),
  remove: (id) => http.del(`api/routers/${id}`),
  resetStats: (id) => http.post(`api/routers/${id}/reset-stats`),
}

export const sessionsApi = {
  online: (limit = 1000) => http.get('api/sessions/online', { limit }),
  disconnect: (id) => http.post(`api/sessions/${id}/disconnect`),
}

export const statsApi = {
  get: () => http.get('api/stats'),
  radius: (hours = 24, ownerId = 0) => http.get('api/stats/radius', ownerId ? { hours, ownerId } : { hours }),
  server: (hours = 1) => http.get('api/stats/server', { hours }),
  clients: (hours = 24, by = 'app', ownerId = 0) => http.get('api/stats/clients', ownerId ? { hours, by, ownerId } : { hours, by }),
}

// ---------- owners (main owner) ----------
export const ownersApi = {
  list: () => http.get('api/owners'),
  create: (body) => http.post('api/owners', body),
  update: (id, body) => http.put(`api/owners/${id}`, body),
  remove: (id) => http.del(`api/owners/${id}`),
  setPassword: (id, newPassword) => http.post(`api/owners/${id}/password`, { newPassword }),
  sites: (id) => http.get(`api/owners/${id}/sites`),
  saveSites: (id, body) => http.put(`api/owners/${id}/sites`, body),
}

// ---------- traffic per member ----------
export const trafficApi = {
  mine: () => http.get('api/me/traffic'),
  of: (ownerId) => http.get(`api/owners/${ownerId}/traffic`),
  reset: (ownerId) => http.post(`api/owners/${ownerId}/traffic/reset`, {}),
  remove: (ownerId, id) => http.del(`api/owners/${ownerId}/traffic/${id}`),
}

// ---------- settings ----------
export const settingsApi = {
  mySites: () => http.get('api/me/sites'),
  saveMySites: (body) => http.put('api/me/sites', body),
  cleanup: () => http.get('api/me/cleanup'),
  saveCleanup: (days) => http.put('api/me/cleanup', { days }),
  runCleanup: (days, dryRun) => http.post('api/me/cleanup/run', { days, dryRun }),
  get: () => http.get('api/settings'), // main owner
  save: (body) => http.put('api/settings', body),
  database: () => http.get('api/system/database'),
  switchDatabase: (body) => http.post('api/system/database', body),
  https: () => http.get('api/system/https'),
  saveHttps: (body) => http.put('api/system/https', body),
  generateCertificate: (host) => http.post('api/system/https/generate', { host }),
  restart: () => http.post('api/system/restart'),
}

// ---------- VPN app: settings, server entries, notices ----------
export const vpnApi = {
  all: () => http.get('api/vpn'),
  saveSettings: (body) => http.put('api/vpn/settings', body),
  createConfig: (body) => http.post('api/vpn/configs', body),
  updateConfig: (id, body) => http.put(`api/vpn/configs/${id}`, body),
  removeConfig: (id) => http.del(`api/vpn/configs/${id}`),
  orderConfigs: (ids) => http.put('api/vpn/configs/order', { ids }),
  createNotice: (body) => http.post('api/vpn/notices', body),
  updateNotice: (id, body) => http.put(`api/vpn/notices/${id}`, body),
  removeNotice: (id) => http.del(`api/vpn/notices/${id}`),
}

// ---------- cloud backups (Google Drive) ----------
export const cloudApi = {
  status: () => http.get('api/cloud/status'),
  settings: () => http.get('api/cloud/settings'),
  saveSettings: (body) => http.put('api/cloud/settings', body),
  recovery: () => http.get('api/cloud/recovery'),
  importRecovery: (kit) => http.post('api/cloud/recovery', kit),
  quota: () => http.get('api/cloud/quota'),
  authStart: () => http.post('api/cloud/auth/start', {}),
  authPoll: (deviceCode) => http.post('api/cloud/auth/poll', { deviceCode }),
  backups: () => http.get('api/cloud/backups'),
  backup: (body = {}) => http.post('api/cloud/backups', body),
  restore: (id, body = {}) => http.post(`api/cloud/backups/${encodeURIComponent(id)}/restore`, body),
  remove: (id) => http.del(`api/cloud/backups/${encodeURIComponent(id)}`),
  history: (limit = 100) => http.get(`api/cloud/history?limit=${limit}`),
}
