// Horizon Connect crash reports: a Cloudflare Worker that takes a report from the mod (after the player clicked
// "Send" in the popup that comes after a crash) and passes it on to a Discord channel, the logs as files.
//
// POST /report, multipart/form-data:
//   version   the mod's version (1.4.1)
//   reason    one line: how the last run ended (the exception and where, or "ended without closing")
//   gamertag  the player's name in Horizon Connect (may be empty)
//   system    Windows version, Azimuth (one line)
//   file      up to 3 files: the crashed run's HorizonConnect log, the end of the server log (host only)
//
// The Discord webhook is a secret of the Worker (DISCORD_WEBHOOK, set in the Cloudflare dashboard), never in the
// mod. LIMIT (a rate limit binding) keeps one address to a few reports a minute.

const MAX_BYTES = 8 * 1024 * 1024;   // Discord takes 10 MB per message

function clean(v, n) {
  return (typeof v === 'string' ? v : '').replace(/[\u0000-\u001f`@]/g, ' ').trim().slice(0, n);
}

export default {
  async fetch(request, env) {
    const url = new URL(request.url);
    if (url.pathname !== '/report') return new Response('Horizon Connect crash reports\n', { status: 404 });
    if (request.method !== 'POST') return new Response('POST only\n', { status: 405 });
    if (!env.DISCORD_WEBHOOK) return new Response('not set up\n', { status: 503 });
    const ip = request.headers.get('cf-connecting-ip') || 'unknown';
    if (env.LIMIT) {
      const { success } = await env.LIMIT.limit({ key: ip });
      if (!success) return new Response('too many reports, try again later\n', { status: 429 });
    }
    if (Number(request.headers.get('content-length') || 0) > MAX_BYTES) return new Response('too big\n', { status: 413 });

    let form;
    try { form = await request.formData(); } catch { return new Response('bad request\n', { status: 400 }); }
    const version = clean(form.get('version'), 20);
    if (!/^\d+\.\d+\.\d+/.test(version)) return new Response('bad request\n', { status: 400 });
    const reason = clean(form.get('reason'), 600);
    const gamertag = clean(form.get('gamertag'), 40);
    const system = clean(form.get('system'), 200);
    const files = form.getAll('file').filter(f => typeof f !== 'string').slice(0, 3);
    let total = 0;
    for (const f of files) total += f.size;
    if (total > MAX_BYTES) return new Response('too big\n', { status: 413 });

    const content = [
      `**Absturzbericht** · Horizon Connect ${version}${gamertag ? ` · ${gamertag}` : ''}`,
      system ? `-# ${system}` : '',
      reason ? '```\n' + reason + '\n```' : '',
    ].filter(Boolean).join('\n').slice(0, 1900);
    const out = new FormData();
    out.append('payload_json', JSON.stringify({ content, allowed_mentions: { parse: [] } }));
    files.forEach((f, i) => out.append(`files[${i}]`, f, clean(f.name, 80).replace(/[^\w.\-]/g, '_') || `log${i}.txt`));
    const r = await fetch(env.DISCORD_WEBHOOK, { method: 'POST', body: out });
    if (!r.ok) return new Response(`discord ${r.status}\n`, { status: 502 });
    return new Response('ok\n');
  },
};
