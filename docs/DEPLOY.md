# Deploying Duck-Dive

Everything runs on Cloudflare's free tier: the API on Workers (with KV storage)
and the setup website on Pages.

## 1. Backend (Cloudflare Worker)
```
cd backend
npm install
npx wrangler login
npx wrangler kv namespace create DUCKDIVE   # copy the printed id into wrangler.toml
npx wrangler deploy                         # prints https://duck-dive-api.<you>.workers.dev
```

## 2. Point the firmware and site at it
- `firmware/include/config.h`: set `API_BASE` to the Worker URL and `SITE_URL` to the site address.
- `site/app.js`: set `API` to the Worker URL + `/api`.
- Rebuild the web installer images: `tools/build_web_firmware.sh 0.1.0`

## 3. Website (Cloudflare Pages)
Cloudflare dashboard -> Workers & Pages -> Create -> Pages -> Connect to Git ->
pick `duck-dive`, build command: *(none)*, output directory: `site`.
It deploys on every push. The site must be served over https for USB installs to work.

## Checking it works
- `curl https://<worker>/api/tide-station?lat=37.93&lon=-122.74` returns Bolinas Lagoon.
- Install from the site in Chrome, set up Wi-Fi from the QR code, and the display
  shows a `SURF-1234` pairing code bottom-left. Enter it on the site and save spots.
