// Horizon Connect crash reports: a Cloudflare Worker that takes a report from the mod (after the player clicked
// "Yes" in the popup that comes after a crash) and passes it on to the developer's Discord channel, the logs as files.
//
// POST /report, multipart/form-data:
//   version   the mod's version (1.4.1)
//   reason    one line: the crash (CRASH: unhandled exception <code> at <where>, or the last EXCEPTION line)
//   gamertag  the player's name in Horizon Connect (may be empty)
//   system    Windows version, Azimuth (one line)
//   file      up to 3 files: the crashed run's HorizonConnect log, the end of the server log (host only)
//
// In a Discord forum channel each kind of crash gets a post of its own (the crash's code and place in its title);
// another report of the same crash goes into that post, so the post collects all of them and can be tagged or
// closed when it is solved (a new report opens it again). In a plain text channel each report is one message.
//
// Secrets and bindings: DISCORD_WEBHOOK (secret, set in the Cloudflare dashboard; never in the mod), LIMIT (rate
// limit per address), KV (which post belongs to which crash, and the report count).

const MAX_BYTES = 8 * 1024 * 1024;   // Discord takes 10 MB per message

function clean(v, n) {
  return (typeof v === 'string' ? v : '').replace(/[\u0000-\u001f`@]/g, ' ').trim().slice(0, n);
}

// What makes two crashes the same: the exception code and where it happened. An address in the plugin itself moves
// with every build, so there the version belongs to it too.
function signature(reason, version) {
  const m = /(?:EXCEPTION|unhandled exception) ([0-9a-fA-F]{8}) at (\S+)/.exec(reason);
  if (!m) return { key: 'unknown', title: 'Unbekannter Absturz' };
  const code = m[1].toLowerCase(), where = m[2];
  const own = /^HorizonConnect/i.test(where);
  return { key: `${code} ${where}${own ? ' ' + version : ''}`, title: `${where} · ${code}${own ? ' · ' + version : ''}` };
}

async function post(webhook, query, payload, files) {
  const out = new FormData();
  out.append('payload_json', JSON.stringify(payload));
  files.forEach((f, i) => out.append(`files[${i}]`, f, clean(f.name, 80).replace(/[^\w.\-]/g, '_') || `log${i}.txt`));
  const url = new URL(webhook);
  url.searchParams.set('wait', 'true');
  for (const [k, v] of Object.entries(query)) url.searchParams.set(k, v);
  return fetch(url, { method: 'POST', body: out });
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

    const sig = signature(reason, version);
    let number = 1;
    if (env.KV) {
      number = Number(await env.KV.get('count') || 0) + 1;
      await env.KV.put('count', String(number));
    }
    const embed = {
      title: `Bericht #${number}`,
      color: 0xe53935,
      fields: [
        { name: 'Version', value: version, inline: true },
        { name: 'Spieler', value: gamertag || '–', inline: true },
        { name: 'System', value: system || '–', inline: false },
        { name: 'Absturz', value: reason ? '```\n' + reason.slice(0, 1000) + '\n```' : '–', inline: false },
      ],
      timestamp: new Date().toISOString(),
    };
    const payload = { embeds: [embed], allowed_mentions: { parse: [] } };

    // The post this crash already has (forum channel), else a new one; a text channel takes plain messages.
    const known = env.KV ? await env.KV.get('post:' + sig.key) : null;
    let r = null;
    if (known) {
      r = await post(env.DISCORD_WEBHOOK, { thread_id: known }, payload, files);
      if (!r.ok) r = null;   // the post was deleted or locked: a new one
    }
    if (!r) {
      r = await post(env.DISCORD_WEBHOOK, {}, { ...payload, thread_name: sig.title.slice(0, 100) }, files);
      if (r.ok && env.KV) {
        const msg = await r.clone().json().catch(() => null);
        if (msg && msg.channel_id) await env.KV.put('post:' + sig.key, msg.channel_id);
      }
      if (!r.ok && r.status === 400) r = await post(env.DISCORD_WEBHOOK, {}, payload, files);   // not a forum channel
    }
    if (!r.ok) return new Response(`discord ${r.status}\n`, { status: 502 });
    return new Response('ok\n');
  },
};
