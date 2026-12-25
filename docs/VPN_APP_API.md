# MikroBase VPN app API (v1)

This document is the contract between a **MikroBase server** and a **VPN client app** (for example *arspand*).
The app has no login screen of its own. The user only types three things — **URL**, **username**, **password** — and the
app does everything else by calling this API. Follow every rule below literally; the "MUST" items are not optional.

* [1. Concepts](#1-concepts)
* [2. Building the URL](#2-building-the-url)
* [3. Common rules](#3-common-rules)
* [4. `POST sync` — sign in and get everything](#4-post-apiclientv1sync)
* [5. `POST notices/seen` — count shown notices](#5-post-apiclientv1noticesseen)
* [5a. `POST sessions` — connection history](#5a-post-apiclientv1sessions)
* [5b. `POST password` — change the password](#5b-post-apiclientv1password)
* [6. Data reference](#6-data-reference)
* [7. What the app MUST do (state machine)](#7-what-the-app-must-do)
* [8. Examples](#8-examples)
* [9. For the panel side (what an owner can set)](#9-panel-side)

---

## 1. Concepts

* **Server** = one MikroBase installation. It has several **sellers** (called *owners* / *members* in the panel). Every
  seller has its own customers, its own VPN servers (configs), its own settings and its own notices.
* The **VPN account** of a customer is the ordinary MikroBase user (username + password) created by the seller. There is no
  separate VPN account.
* A seller can have **several domains** (a domain may change; the old ones keep working). The server finds the seller **by
  the host name of the request** (the domain in the URL the user typed). So two sellers can have a customer with exactly
  the same username: each customer reaches only its own seller's data when it uses its seller's domain.
* One request (`sync`) both **authenticates** the user and **returns the data** (settings, configs, notices). There is no
  token and no session: every call carries `username` and `password`.

## 2. Building the URL

The user enters a base URL when importing, for example:

| User typed                              | Request URL the app MUST call                                  |
|-----------------------------------------|----------------------------------------------------------------|
| `https://vpn.shop-a.com`                | `https://vpn.shop-a.com/api/client/v1/sync`                    |
| `https://vpn.shop-a.com/`               | `https://vpn.shop-a.com/api/client/v1/sync`                    |
| `https://shop.example.com:8443/account` | `https://shop.example.com:8443/account/api/client/v1/sync`     |

Rules:

1. Take the text exactly as typed, trim spaces, remove **trailing `/`**, then append `/api/client/v1/sync` (or
   `/api/client/v1/notices/seen`). Keep the host, port **and any path prefix** the user typed — a seller can serve the panel on
   a path such as `/account`.
2. The scheme MUST be `https`. Refuse `http://` at import time (do not send the password in clear text). Normal TLS
   certificate validation applies; never disable it.
3. Never rewrite the host. The **host name decides which seller answers**; resolving it to an IP and connecting by IP breaks
   this. Use the name (SNI and `Host` header must be the name).
4. Save the URL together with the username and password after the first successful `sync` (HTTP 200).

## 3. Common rules

* Method `POST`, header `Content-Type: application/json`, body is a JSON object, UTF-8.
* Every answer is JSON:
  * success: `{"ok": true, "data": { ... }}`
  * error: `{"ok": false, "error": "<human readable text>", "code": "<machine code>"}` — branch on `code` / HTTP status, never
    on the text.
* Time values are Unix seconds (UTC). `serverTime` in the answer is the server clock; use it, not the phone clock, when
  you compare with `endsAt`.
* **Client info (send it in every request body, all four optional):** `platform` (`"android"`, `"ios"`, ...), `osVersion` (for
  example `"Android 14 (API 34)"`), `appVersion` and `coreVersion` (the version of ArsPandCore). The panel shows the number
  of requests per platform / OS / app / core version in **Dashboard → App requests**, so the seller knows which versions
  are in use. Plain text, at most 48 characters each (more is cut, control characters are removed); a missing field shows as
  "unknown". Only requests of users that signed in are counted. The fields do not change the answer.
* Request timeout: use 15–20 s. Do not retry in a tight loop (see 7.4).

### Error codes

| HTTP | `code`                | Meaning                                                              | App MUST …                                            |
|------|-----------------------|----------------------------------------------------------------------|--------------------------------------------------------|
| 200  | –                     | OK                                                                   | save / apply data                                      |
| 400  | `bad_request`         | Missing or malformed field                                           | treat as a bug; keep data                              |
| 401  | `invalid_credentials` | Username or password is wrong (or unknown for this domain)           | **delete the saved configs and settings** (see 7.3)    |
| 403  | `account_disabled`    | The customer was switched off by the seller                          | keep the saved data, show the `error` text             |
| 409  | `seller_required`     | The URL is a shared address and several sellers have this username   | ask the user for the seller name, resend with `seller` |
| 400  | `weak_password`       | (`password` only) the new password is not 4 to 64 characters         | show the message, ask for another one                  |
| 429  | `too_many_attempts`   | Too many wrong passwords from this IP+username                       | keep data, wait several minutes                        |
| 5xx  | –                     | Server problem                                                       | keep data, retry later                                 |
| –    | –                     | Network error / timeout / TLS error / non-JSON answer                | keep data, retry later                                 |

**Important:** only HTTP **401 with `code = invalid_credentials`** means "the credentials are wrong". Anything else — network
down, 5xx, 429, a captive portal answering HTML — MUST NOT delete the user's data.

## 4. `POST /api/client/v1/sync`

Authenticates the user and returns the account state plus (when changed) settings, configs and notices.

### Request

```json
{
  "username": "ali",
  "password": "secret",
  "etag": "v1-0123456789abcdef",
  "seller": "shopa"
}
```

| Field      | Type   | Required | Notes                                                                                                   |
|------------|--------|----------|---------------------------------------------------------------------------------------------------------|
| `username` | string | yes      | 1–64 chars, exactly as the user typed it                                                                |
| `password` | string | yes      | 1–64 chars                                                                                              |
| `etag`     | string | no       | The `etag` of the data the app currently holds. Omit it (or send `""`) the first time.                  |
| `seller`   | string | no       | Only after a `409 seller_required`: the username of the seller. Not needed on a seller's own domain.    |

### Response `200`

```json
{
  "ok": true,
  "data": {
    "etag": "v1-0123456789abcdef",
    "serverTime": 1765000000,
    "changed": true,
    "account": {
      "username": "ali",
      "enable": true,
      "sharedUsers": 1,
      "onlineSessions": 1,
      "profiles": [ { "...": "see 6.4" } ]
    },
    "settings": { "dns": "1.1.1.1", "refreshIntervalSeconds": 1800, "reconnectDelaySeconds": 15 },
    "configs": [ { "...": "see 6.2" } ],
    "notices": [ { "...": "see 6.3" } ]
  }
}
```

* `account` is **always** present and changes all the time (remaining volume / time, `onlineSessions` = how many connections of
  this user are online right now). It is **not** part of the `etag`.
* `changed` is `true` when the `etag` you sent differs from the current one. Only then `settings`, `configs` and `notices`
  are present. When `changed` is `false` those three keys are **absent**: keep what you have.
* After a `changed: true` answer, **replace** the whole stored list of configs, the settings and the notices with the new
  ones (do not merge: a missing config means the seller deleted it) and store the new `etag`.
* The `etag` covers settings + configs + notices *as this user must see them*. Notices that a user has already seen the
  maximum number of times disappear from the list, which changes the etag — that is expected.

## 5. `POST /api/client/v1/notices/seen`

Tell the server that notices were actually **shown** to the user, so it can enforce `maxViews`.

```json
{ "username": "ali", "password": "secret", "ids": [12, 13], "seller": "shopa" }
```

* `ids`: 1–100 notice ids that were shown. Response: `{"ok":true,"data":{"counted":2}}` (`counted` = how many were
  counted; unknown ids / notices of other sellers are ignored).
* Same authentication, same errors as `sync` (`401`, `409`, `429`, ...).
* Call it **once per display** (see 7.5). If the call fails, store the ids and send them with the next successful
  connection; do not show the notice again meanwhile in the same app run.
* The following `sync` will no longer contain a notice whose `maxViews` was reached.

## 5a. `POST /api/client/v1/sessions`

The connection history of the user (the RADIUS sessions), newest first, in pages. Call it **only when the user opens that
screen** — never in the background and never as part of the refresh.

```json
{ "username": "ali", "password": "secret", "limit": 50, "before": 0, "seller": "shopa" }
```

| Field    | Type   | Notes                                                                                              |
|----------|--------|----------------------------------------------------------------------------------------------------|
| `limit`  | number | 1–100, default 50.                                                                                 |
| `before` | number | `0` / absent = the first page; otherwise the `nextBefore` of the previous answer.                  |

Response `200`:

```json
{"ok":true,"data":{"serverTime":1765000000,"nextBefore":8812,"sessions":[
  {"id":8830,"active":true,"startedAt":1764990000,"endedAt":0,"durationSeconds":10000,"framedIp":"10.1.1.7",
   "downloadBytes":123456789,"uploadBytes":2345678,"terminateCause":""}]}}
```

* `active: true` = online now (`endedAt` is `0`, `durationSeconds` counts up to `serverTime`).
* `nextBefore` is `0` on the last page, otherwise send it as `before` to get the next (older) page. Do not compute it yourself.
* `downloadBytes` / `uploadBytes` are from the user's point of view. `terminateCause` is the RADIUS cause (for example
  `User-Request`, `Session-Timeout`, `Lost-Carrier`) and is empty while the session is online.
* Same authentication and errors as `sync`. Not counted in `etag`; nothing to save in the app.

## 5b. `POST /api/client/v1/password`

The user changes its own password.

```json
{ "username": "ali", "password": "old-secret", "newPassword": "new-secret", "seller": "shopa" }
```

* Response `200`: `{"ok":true}`. Errors: `401 invalid_credentials` (the old password is wrong), `400 weak_password` (the new one
  is not 4 to 64 characters), `429`, `409 seller_required` as in `sync`.
* `password` is the **saved** password of the account. If the app asks the user to type the current password (recommended), it compares
  it with the saved one locally and shows its own error; it never sends a typed-in value that differs from the saved one, so a `401`
  here has the same meaning as in `sync` (section 7.3).
* **After `200` the app MUST replace the saved password with the new one** (secure storage) before anything else.
* If the request ends without an answer (timeout, connection lost) the result is unknown: call `sync` with the **new** password
  first; `200` means it was changed (keep the new one); `401` means it was not, so keep the old one and let the user retry.
* The password is also the user's password for every other service of the seller (for example the Wi-Fi / hotspot login): tell
  the user that it changes everywhere. Other devices that still send the old password get `401 invalid_credentials` on their next
  `sync`, which deletes their configs (section 7.3) until the user types the new password there.
* The user's sessions in the web portal are closed.

## 6. Data reference

### 6.1 `settings`

| Field                    | Type   | Meaning                                                                                                             |
|--------------------------|--------|---------------------------------------------------------------------------------------------------------------------|
| `dns`                    | string | IP address (IPv4 or IPv6) of the DNS server the tunnel MUST use. **Empty string = not set**: use the phone's own DNS. |
| `refreshIntervalSeconds` | number | How often the app asks again while it runs (default 1800 = 30 min; the seller can change it, 300 … 86400).          |
| `reconnectDelaySeconds` | number | How long the app waits before it connects again after its user was disconnected from the server (default 15; 1 … 3600). |

### 6.2 `configs[]` — the VPN servers (already ordered as the seller wants; keep this order in the UI)

| Field         | Type      | Meaning                                                                                                                       |
|---------------|-----------|-------------------------------------------------------------------------------------------------------------------------------|
| `id`          | number    | Stable id of the config. Use it to keep the user's selection after a refresh.                                                  |
| `name`        | string    | Display name.                                                                                                                  |
| `host`        | string    | Server domain or IP address to connect to.                                                                                     |
| `port`        | number    | TCP port, 1–65535.                                                                                                             |
| `country`     | string    | ISO 3166-1 alpha-2 in capitals (`"DE"`), or `""`. **Replace it with the flag icon** in the UI (see below). Never show the letters when you can draw the flag. |
| `protocol`    | string    | `"tcp"` (plain TCP) or `"tls"` (TLS inside TCP). Exactly one value: use that transport, do not try the other one.   |
| `sni`         | string    | "Host / SNI" name. With `tls` it is the TLS server name (SNI) of the handshake (empty = use `host`); with `tcp` the app does not use it directly. The server has already put it into `header` where the seller wrote `[host]`, so the app does not substitute anything. |
| `header`      | string    | **Base64** of the handshake bytes (see below), with `[crlf]` / `[host]` already replaced by the server. Empty string = no header. |
| `udpOverTcp`  | boolean   | `true` = tunnel UDP traffic over this TCP/TLS connection ("enable UDP over TCP").                                              |
| `minTunnels`  | number    | Minimum number of parallel tunnels (connections) to keep open, ≥ 1.                                                            |
| `maxTunnels`  | number    | Maximum number of parallel tunnels, ≥ `minTunnels`, ≤ 64.                                                                      |

**Flag icon.** Map the two letters to the flag. On Android/iOS the regional-indicator emoji is enough: for `"DE"` use the
two code points `U+1F1E9 U+1F1EA` (letter `A` = `U+1F1E6`, so code point = `0x1F1E6 + (letter - 'A')`). Windows does not
render flag emoji — bundle SVG flags there. If `country` is empty show a neutral globe icon.

**`header` — the handshake packet.** After the TCP (and, for `tls`, the TLS) connection to `host:port` is established, the
**first thing the app sends** is exactly these bytes, **before** any tunnel traffic, then it waits for the server's answer
as defined by your tunnel protocol.

* The JSON value is **Base64** (standard alphabet, with `=` padding) of the raw bytes. **Always decode it to bytes** — do
  not treat it as text. Text headers (an HTTP request line, for example) are simply the Base64 of their UTF-8 bytes, binary
  headers (random bytes, `0x16 0x03 ...`) are handled the same way. Maximum 4096 bytes.
* Empty string means: send nothing extra.
* Do not trim, re-encode, add or normalize line endings. The bytes on the wire are precisely the decoded ones.
* The seller can write `[crlf]` (a line break) and `[host]` (the `sni`, or the `host` when `sni` is empty) in the header text, for
  example `GET / HTTP/1.1[crlf]Host: [host][crlf][crlf]`. **The server replaces them before it answers** (`[crlf]` → bytes
  `0D 0A`, `[host]` → the name; case does not matter), so the decoded `header` never contains these markers and works the
  same for `tcp` and `tls`. The app must not replace anything itself.

### 6.3 `notices[]` — messages for the user

| Field       | Type   | Meaning                                                                                                                  |
|-------------|--------|--------------------------------------------------------------------------------------------------------------------------|
| `id`        | number | Notice id (use it for `notices/seen`).                                                                                    |
| `title`     | string | Short title (may be empty).                                                                                               |
| `body`      | string | The message, **Markdown subset** (see below).                                                                             |
| `format`    | string | Always `"markdown"` in v1. Ignore unknown formats by showing `body` as plain text.                                        |
| `direction` | string | `"auto"`, `"rtl"` or `"ltr"`: text direction of the whole message. `auto` = decide from the first strong character.       |
| `maxViews`  | number | How many times **this user** may see it. `0` = every time until the seller removes it. The server already filters the list: everything in `notices` is allowed to be shown now. |
| `endsAt`    | number | Unix time after which the notice must not be shown any more (`0` = no end). Check it against `serverTime`/the clock too.  |

Show the notices **after the user entered the app** (once the sync succeeded), one after another (a dialog or a banner
with "OK"), oldest id first. Emoji are plain Unicode in `body` — render them as they are.

**Markdown subset** — implement exactly this, treat everything else as plain text:

* `# Heading`, `## Heading`, `### Heading` (line starts with 1–3 `#` and a space)
* `**bold**`, `*italic*` (or `_italic_`), `~~strike~~`, `` `code` ``
* links `[text](https://example.com)` — allowed schemes only: `http`, `https`, `tg`, `mailto`; any other scheme (for
  example `javascript:`) MUST be shown as plain text, not as a link. Open links in the external browser.
* bullet lists (`- item` / `* item`) and quotes (`> text`). There are no numbered lists in v1: show `1. item` as plain text.
* blank line = new paragraph, single line break = line break. **Never** interpret HTML: show `<` and `>` literally.

### 6.4 `account.profiles[]`

Informational (the user's plans); none of it is needed to connect. Fields: `id`, `profileId`, `name`, `nameForUsers` (the
name to show to the user — prefer it when not empty), `status` (`active` / `waiting` / `expired`), `assignedAt`, `startedAt`,
`expiresAt`, `endedAt` (Unix seconds, `0` = not set), `remainingSeconds` (seconds left; `-1` = time is not limited; for an `expired` profile it is what was left when it ended, usually `0`. To show "expired N ago" compute `serverTime - expiresAt`),
`downloadRemaining`, `uploadRemaining`, `totalRemaining` (bytes left; the one that is not limited is `0` together with a
`0` limit), `validitySeconds`, `downloadLimit`, `uploadLimit`, `totalLimit` (bytes, `0` = unlimited). Show a summary of the
first `active` profile if you like (used = limit − remaining).

## 7. What the app MUST do

### 7.1 Import

1. User types URL, username, password. Validate: URL parses, scheme `https` (otherwise show an error and stop).
2. Call `sync` without `etag`.
3. `200` → **save** URL, username, password (use the platform secure storage), the returned `etag`, settings, configs.
   Show the configs; show the notices (7.5).
4. `401 invalid_credentials` → show "wrong username or password" and **do not save** anything.
5. `409 seller_required` → ask for the seller name, repeat with `seller`; save `seller` together with the other values when
   it succeeds and send it with every later call.
6. Any other error → show it, do not save.

### 7.2 Refresh

* At app start, **after every app foreground**, and then every `refreshIntervalSeconds` while the app is open, call `sync`
  with the saved `etag`. Also call it before a connection attempt fails over to "all servers failed".
* `changed: false` → nothing to do (but update the account/usage view from `account`).
* `changed: true` → replace settings, configs, notices and etag as described in section 4. If the config the user is
  currently connected to disappeared or changed, tell the user and reconnect/disconnect as your UX requires; do not drop a
  working connection just because a refresh happened.

### 7.3 Wrong credentials later (password changed, user deleted)

HTTP `401` + `invalid_credentials` on a **refresh** means the seller changed or removed the account:

1. Disconnect the VPN, **delete all configs, settings, notices and the etag**.
2. Keep the URL and the username so the user only has to type a new password; show "the account is no longer valid".
3. Do not keep trying with the old password (the server blocks repeated wrong attempts with `429`).

Every other failure keeps the old data (so the VPN keeps working while the server is unreachable).
`403 account_disabled`: keep the data, show the message, and the app may refuse to start new tunnels.

### 7.4 Retry policy

On network error / 5xx: retry after 30 s, then 1 min, 2 min, 5 min (cap), reset on success. On `429`: wait at least 5
minutes. Never send more than one `sync` per 10 seconds.

### 7.5 Notices and counting

1. After a successful `sync`, build the list to show: every notice from `notices` with `endsAt == 0` or `endsAt > serverTime`.
2. Show each one. At the moment it is displayed on screen (not merely downloaded) call `notices/seen` with its id.
3. Do not show the same notice again in the same app run. The server stops sending it after `maxViews` displays; with
   `maxViews = 0` it will be delivered again at every cold start — show it again at app start, not at every background refresh.

### 7.6 Connecting (summary)

Pick a config (the user's choice or the first). Open TCP to `host:port`; if `protocol` is `"tls"`, start TLS with SNI = `sni` or
`host`; send the `header` bytes (if not empty); continue with the tunnel protocol. Keep between `minTunnels` and
`maxTunnels` parallel tunnels; when `udpOverTcp` is true carry UDP in the tunnel. Use `settings.dns` as the tunnel's DNS
when it is not empty.

### 7.7 Security

* Store the password only in the OS secure storage; never log it, never put it in a URL.
* Pin nothing to IPs; trust the system certificate store.
* Treat every string from the server as untrusted text (no HTML, no script).

## 8. Examples

First import:

```http
POST https://vpn.shop-a.com/api/client/v1/sync
Content-Type: application/json

{"username":"ali","password":"secret"}
```

```json
{"ok":true,"data":{"etag":"v1-9a1c2e3d4b5f6071","serverTime":1765000000,"changed":true,
 "account":{"username":"ali","enable":true,"sharedUsers":1,"profiles":[]},
 "settings":{"dns":"1.1.1.1","refreshIntervalSeconds":1800,"reconnectDelaySeconds":15},
 "configs":[{"id":3,"name":"Berlin","host":"de1.example.com","port":443,"country":"DE","protocol":"tls",
   "sni":"cdn.example.com","header":"R0VUIC8gSFRUUC8xLjENCg0K","udpOverTcp":true,"minTunnels":2,"maxTunnels":8}],
 "notices":[{"id":12,"title":"Welcome","body":"**Hello** 👋 see [our channel](https://t.me/example)","format":"markdown",
   "direction":"auto","maxViews":3,"endsAt":0}]}}
```

Refresh, nothing changed:

```json
{"username":"ali","password":"secret","etag":"v1-9a1c2e3d4b5f6071"}
→ {"ok":true,"data":{"etag":"v1-9a1c2e3d4b5f6071","serverTime":1765001800,"changed":false,"account":{...}}}
```

Wrong password:

```json
→ HTTP 401 {"ok":false,"error":"Wrong username or password","code":"invalid_credentials"}
```

Shared address, two sellers with the same username:

```json
→ HTTP 409 {"ok":false,"error":"Several sellers have this username: enter the name of your seller","code":"seller_required"}
```

Count a displayed notice:

```json
{"username":"ali","password":"secret","ids":[12]}  →  {"ok":true,"data":{"counted":1}}
```

## 9. Panel side

(For information; the app never calls these.) In the MikroBase panel every member has the menu **VPN**:

* **Servers** — add / edit / delete / reorder configs (name, host, port, country, TCP/TLS, SNI, header as Text / Hex, UDP
  over TCP, min/max tunnels, enable switch; the protocol is one choice, TCP or TLS). The header editor takes text (with the
  `[crlf]` and `[host]` markers and `\xHH` escapes) or hex, and stores exact bytes.
* **Notices** — Markdown text with toolbar and live preview, direction, "show N times per user", time window, enable switch.
  Editing the text or the limit resets the counters so every user sees the new text again.
* **Settings** — DNS address and refresh interval.
* **Settings → Addresses** — the domains of the member. A member can add **several domains**; when a domain changes the
  old one stays in the list and keeps working. The app finds the right seller by the domain it was given.

The panel API (`/api/vpn*`, cookie session) is internal and may change; the app MUST only use `/api/client/v1/*`.
