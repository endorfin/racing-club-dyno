// node firmware/preview.mjs  shows the page of the dyno without one, ?state= picks a state
import { createServer } from 'node:http'
import { readFileSync } from 'node:fs'

const page = new URL('dyno/page.html', import.meta.url)
const base = {
  version: '0.2.0',
  ssid: 'Rennbahn',
  wifi: true,
  turned: false,
  brightness: 80,
  panel: 0,
  found: 'ILI9341',
  mirrored: false,
  inverted: false,
  style: 'curve',
  roller: 19,
  slits: 12
}
const states = {
  ok: {},
  wifi: { wifi: false, ssid: '' },
  lost: { wifi: false },
  update: { update: { version: '0.3.0', state: 'offered', progress: 0 } },
  loading: { update: { version: '0.3.0', state: 'loading', progress: 42 } },
  failed: { update: { version: '0.3.0', state: 'failed', progress: 0 } }
}
const networks = [
  { ssid: 'Rennbahn', rssi: -48, secure: true },
  { ssid: 'Werkstatt', rssi: -66, secure: true },
  { ssid: 'Gast', rssi: -80, secure: false }
]

createServer((request, response) => {
  const state = new URL(request.headers.referer ?? 'http://x/', 'http://x').searchParams.get('state')
  if (request.url.startsWith('/status')) {
    if (state === 'down') return response.writeHead(503).end()
    response.setHeader('Content-Type', 'application/json')
    return response.end(JSON.stringify({ ...base, ...states[state ?? 'ok'] }))
  }
  if (request.url === '/scan') {
    return setTimeout(() => response.end(JSON.stringify(networks)), 1500)
  }
  if (request.url === '/settings') {
    let body = ''
    request.on('data', (part) => (body += part))
    return request.on('end', () => {
      Object.assign(base, JSON.parse(body))
      response.end('ok')
    })
  }
  if (request.method === 'POST') return response.end('ok')
  response.setHeader('Content-Type', 'text/html; charset=utf-8')
  response.end(readFileSync(page))
}).listen(Number(process.env.PORT ?? 4752), '127.0.0.1')
