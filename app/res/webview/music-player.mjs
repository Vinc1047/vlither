const native = window.chrome?.webview;
const notify = (type, info = {}) => {
  const data = { musicPlayer: true, type, ...info };
  if (native) native.postMessage(JSON.stringify(data));
  else window.parent.postMessage(data, location.origin);
};
const listen = (fn) => {
  if (native) native.addEventListener('message', ({ data }) => fn(typeof data === 'string' ? JSON.parse(data) : data));
  else window.addEventListener('message', (event) => {
    if (event.source === window.parent && event.origin === location.origin && event.data?.musicRoom) fn(event.data);
  });
};

const ytHost = 'https://www.youtube.com';
const ytID = /^[\w-]{11}$/;
const ytListID = /^[\w-]{2,128}$/;
let youtube, soundcloud;
function loadScript(src, ready) {
  return new Promise((resolve, reject) => {
    const script = document.createElement('script');
    script.src = src;
    script.onerror = reject;
    ready(script, resolve);
    document.head.append(script);
  });
}
function youtubeAPI() {
  return youtube ||= loadScript(ytHost + '/iframe_api', (script, resolve) => {
    window.onYouTubeIframeAPIReady = () => resolve(window.YT);
  }).catch((error) => { youtube = null; throw error; });
}
function soundcloudAPI() {
  return soundcloud ||= loadScript('https://w.soundcloud.com/player/api.js', (script, resolve) => {
    script.onload = () => resolve(window.SC);
  }).catch((error) => { soundcloud = null; throw error; });
}

export function collectionSource(raw) {
  if (typeof raw !== 'string') return null;
  let url;
  try { url = new URL(raw); } catch { return null; }
  if (!['https:', 'http:'].includes(url.protocol) || url.username || url.password || url.port) return null;
  if (['youtube.com', 'www.youtube.com', 'music.youtube.com', 'm.youtube.com', 'youtu.be'].includes(url.hostname)) {
    const list = url.searchParams.get('list');
    if (ytListID.test(list || '')) return { youtube: list };
  }
  if (['on.soundcloud.com','snd.sc'].includes(url.hostname) && /^\/[\w-]+\/?$/.test(url.pathname)) return {soundcloud:url.href};
  if (['soundcloud.com', 'www.soundcloud.com', 'm.soundcloud.com'].includes(url.hostname) &&
      /^\/[\w-]+\/(?:sets\/)?[\w-]+\/?$/.test(url.pathname)) return {soundcloud:'https://soundcloud.com'+url.pathname,single:!url.pathname.includes('/sets/')};
  return null;
}

function embed(host, src) {
  const iframe = document.createElement('iframe');
  iframe.title = 'Music player';
  iframe.allow = 'autoplay; encrypted-media; fullscreen';
  iframe.allowFullscreen = true;
  iframe.referrerPolicy = 'strict-origin-when-cross-origin';
  iframe.src = src;
  host.replaceChildren(iframe);
  return iframe;
}

function soundcloudFrame(host, url) {
  return embed(host, 'https://w.soundcloud.com/player/?url=' + encodeURIComponent(url) + '&auto_play=false&show_artwork=false&show_comments=false&show_reposts=false&show_teaser=false&visual=false');
}

async function expand(host, source) {
  let player;
  let timer;
  const deadline = new Promise((_, reject) => { timer = setTimeout(() => reject(new Error('Playlist unavailable')), 12000); });
  const load = async () => {
    if (source.youtube) {
      const YT = await youtubeAPI();
      const query = new URLSearchParams({ enablejsapi: 1, origin: location.origin, listType: 'playlist', list: source.youtube, controls: 0 });
      return new Promise((resolve, reject) => {
        player = new YT.Player(embed(host, ytHost + '/embed/videoseries?' + query), { events: {
          onReady: ({ target }) => target.cuePlaylist({ list: source.youtube, listType: 'playlist' }),
          onStateChange: ({ target }) => {
            const videos = target.getPlaylist();
            if (videos?.length) resolve(videos.slice(0, 100).filter(id => ytID.test(id)).map(id => ytHost + '/watch?v=' + id));
          },
          onError: reject,
        } });
      });
    }
    const SC = await soundcloudAPI();
    return new Promise((resolve, reject) => {
      player = SC.Widget(soundcloudFrame(host, source.soundcloud));
      player.bind(SC.Widget.Events.READY, () => player.getSounds(sounds => resolve(sounds.slice(0, 100)
        .filter(sound => sound.permalink_url).map(sound => ({url:sound.permalink_url,duration:Math.round(Number(sound.duration) || 0)})))));
      player.bind(SC.Widget.Events.ERROR, reject);
    });
  };
  try { return await Promise.race([load(), deadline]); }
  finally { clearTimeout(timer); player?.destroy?.(); host.replaceChildren(); }
}

if (document.querySelector('#player')) startBridge();

function startBridge() {
  const host = document.querySelector('#player');
  const collection = document.querySelector('#collection');
  let expanding = false;
  let current = null;
  let desired = null;
  let playback = null;
  let appliedAction = '';
  let metadataSent = false;
  let ended = false;
  let failed = false;
  let mediaGeneration = 0;
  let seeking = false;
  let lastDuration = 0;
  let durationGrowth = 0;

  function signal(type, data = {}) {
    if (current?.id) notify(type, { track: current.id, ...data });
  }
  function finish() {
    if (lastDuration > 0 && desired?.playing &&
        desired.position + Math.max(0, performance.now() - desired.received) < lastDuration - 1000) return;
    if (!ended && desired?.playing) {
      ended = true;
      signal('ended');
    }
  }
  function fail() {
    if (failed) return;
    failed = true;
    signal('error');
  }

  function sync() {
    if (!playback || !desired || failed || seeking) return;
    const active = playback;
    const generation = mediaGeneration;
    const action = desired.action;
    const position = desired.position + (desired.playing ? Math.max(0, performance.now() - desired.received) : 0);
    const resume = appliedAction !== action;
    if (resume) ended = false;
    if (ended) return;
    seeking = true;
    active.read((actual, duration, live) => {
      if (generation !== mediaGeneration) return;
      seeking = false;
      if (action !== desired.action) return;
      if (duration > 0 && lastDuration > 0) {
        if (duration - lastDuration > 300) durationGrowth++;
        else if (duration !== lastDuration) durationGrowth = 0;
      }
      if (duration > 0) lastDuration = duration;
      if (live || durationGrowth >= 3) { active.pause(); fail(); return; }
      if (!metadataSent && duration > 0 && duration <= 86400000 && desired.host) {
        metadataSent = true;
        signal('duration', { duration: Math.round(duration) });
      }
      if (duration > 0 && position >= duration && desired.playing) {
        finish();
        return;
      }
      active.volume(desired.volume);
      if (Math.abs(actual - position) > 1500) active.seek(Math.max(0, position));
      if (resume || active.paused()) {
        if (desired.playing) active.play();
        else active.pause();
      } else if (!desired.playing) active.pause();
      appliedAction = action;
    });
  }

  async function loadTrack(track) {
    const generation = ++mediaGeneration;
    playback?.destroy();
    playback = null;
    current = track;
    metadataSent = ended = failed = seeking = false;
    lastDuration = durationGrowth = 0;
    appliedAction = '';
    host.replaceChildren();
    if (!track) return;
    const url = new URL(track.url);
    const present = () => generation === mediaGeneration;
    const ready = (value) => {
      if (!present()) return;
      playback = value;
      sync();
    };
    if (url.hostname === 'www.youtube.com' && ytID.test(url.searchParams.get('v') || '')) {
      const YT = await youtubeAPI();
      if (!present()) return;
      const params = new URLSearchParams({ enablejsapi: 1, origin: location.origin, controls: 0, playsinline: 1 });
      const frame = embed(host, ytHost + '/embed/' + url.searchParams.get('v') + '?' + params);
      new YT.Player(frame, { events: {
        onReady: ({ target: player }) => ready({
          read: cb => cb(player.getCurrentTime()*1000, player.getDuration()*1000, player.getVideoData?.()?.isLive === true),
          paused: () => [YT.PlayerState.PAUSED, YT.PlayerState.CUED, YT.PlayerState.UNSTARTED].includes(player.getPlayerState()),
          seek: ms => player.seekTo(ms/1000, true), play: () => player.playVideo(), pause: () => player.pauseVideo(),
          volume: v => v === 0 ? player.mute() : (player.unMute(), player.setVolume(v)),
          destroy: () => player.destroy(),
        }),
        onStateChange: ({ data }) => { if (present() && data === YT.PlayerState.ENDED) finish(); },
        onAutoplayBlocked: () => { if (present()) signal('autoplay'); },
        onError: () => { if (present()) fail(); },
      } });
    } else if (url.hostname === 'soundcloud.com') {
      const SC = await soundcloudAPI();
      if (!present()) return;
      const widget = SC.Widget(soundcloudFrame(host, track.url));
      const events = SC.Widget.Events;
      let paused = true;
      let duration = 0;
      widget.bind(events.PLAY, () => { paused = false; });
      widget.bind(events.PAUSE, () => { paused = true; });
      widget.bind(events.FINISH, () => { if (present()) finish(); });
      widget.bind(events.ERROR, () => { if (present()) fail(); });
      widget.bind(events.READY, () => {
        widget.getDuration(value => { duration = value; });
        ready({
          read: cb => widget.getPosition(position => cb(position, duration)),
          paused: () => paused,
          seek: ms => widget.seekTo(ms), play: () => widget.play(), pause: () => widget.pause(),
          volume: v => widget.setVolume(v),
          destroy: () => Object.values(events).forEach(event => widget.unbind(event)),
        });
      });
    } else fail();
  }

  listen(async (data) => {
    if (data.type === 'expand') {
      if (expanding) return;
      expanding = true;
      const source = collectionSource(data.url);
      try {
        const links = source ? await expand(collection, source) : [data.url];
        notify('expanded', { links, collection: !!source && !source.single, request: data.request });
      } catch {
        notify('expanded', { links: source?.single ? [source.soundcloud] : [], request: data.request });
      } finally { expanding = false; }
    } else if (data.type === 'state') {
      desired = {
        position: Math.max(0, Number(data.position) || 0), received: performance.now(),
        playing: data.playing === true, volume: Math.max(0, Math.min(100, Number(data.volume)||0)),
        host: data.host === true, action: String(data.action),
      };
      if (data.track?.id !== current?.id) {
        try { await loadTrack(data.track); } catch { fail(); }
      } else sync();
    } else if (data.type === 'resume') {
      playback?.play();
    }
  });
  setInterval(sync, 1200);
  notify('ready');
}
