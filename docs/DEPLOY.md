# Deploying Duck-Dive

Everything runs on Cloudflare's free tier: the API on Workers (with KV storage)
and the setup website on Pages.

## 1. Backend (Cloudflare Worker)
```
cd backend
npm install
npx wrangler login
npx wrangler kv namespace create DUCKDIVE   # copy the printed id into wrangler.toml
npx wrangler deploy                         # also attaches the /api/* route
```

## 2. Addresses (already set)
Site and API share one address: **https://duckdive.andromedaarchive.net**
- The site is a Cloudflare Pages project with `duckdive.andromedaarchive.net` as its custom domain.
- The Worker is routed at `duckdive.andromedaarchive.net/api/*` (see `backend/wrangler.toml`).
- Firmware: `API_BASE` / `SITE_URL` in `firmware/include/config.h`. Site: `API` in `site/app.js` is `/api`.
- If the domain ever changes, update those, run `tools/build_web_firmware.sh`, and re-flash displays.

## 3. Website (Cloudflare Pages)
Cloudflare dashboard -> Workers & Pages -> Create -> Pages -> Connect to Git ->
pick `duck-dive`, build command: *(none)*, output directory: `site`.
Then Custom domains -> add `duckdive.andromedaarchive.net`.
It deploys on every push. The site must be served over https for USB installs to work.

## Checking it works
- `curl https://duckdive.andromedaarchive.net/api/tide-station?lat=37.93&lon=-122.74` returns Bolinas Lagoon.
- Install from the site in Chrome, set up Wi-Fi from the QR code, and the display
  shows a `SURF-1234` pairing code bottom-left. Enter it on the site and save spots.
