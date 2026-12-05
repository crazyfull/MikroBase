import { http } from './http.js'

// The user portal API (the end user of an owner).
export const portalApi = {
  me: () => http.get('api/me'),
  login: (username, password, seller) => http.post('api/login', seller ? { username, password, seller } : { username, password }),
  logout: () => http.post('api/logout'),
  sessions: (limit = 100) => http.get('api/sessions', { limit }),
  changePassword: (currentPassword, newPassword) => http.post('api/password', { currentPassword, newPassword }),
}
