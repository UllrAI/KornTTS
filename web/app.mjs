const $ = selector => document.querySelector(selector);
// The public demo tracks actions only. Do not load analytics on forks or localhost.
if (location.hostname === 'korntts.ullrai.com') {
  const script = document.createElement('script');
  script.async = true;
  script.src = 'https://track.pixmiller.com/script.js';
  Object.assign(script.dataset, {
    websiteId: '86a630b1-8298-4735-9fa7-52fd18060839', domains: location.hostname,
    excludeSearch: 'true', excludeHash: 'true', doNotTrack: 'true'
  });
  document.head.append(script);
}

const zh = document.documentElement.lang.startsWith('zh');
const t = (en, cn) => zh ? cn : en;
const audio = $('#speech');
const text = $('#text'), play = $('#play'), seek = $('#seek'), download = $('#download');
const speed = $('#speed'), pitch = $('#pitch'), notice = $('#notice');
const examples = JSON.parse($('#examples').textContent);
const allExamples = Object.values(examples).flat();
let remaining = [];
const errors = {
  load: t('Could not load the engine. Reload the page to retry.', '引擎加载失败，请刷新重试。'),
  length: t('The audio would exceed five minutes. Try a shorter passage.', '音频超过五分钟，请缩短文字。'),
  text: t('Enter some Mandarin or English text.', '请输入普通话或英文文本。'),
  blocked: t('Playback was blocked. Tap Play to try again.', '浏览器阻止了播放，请再点一次播放。'),
  sound: t('Playback unavailable. You can still save the WAV.', '无法播放，仍可下载 WAV 文件。')
};
const reduced = matchMedia('(prefers-reduced-motion: reduce)');
const worker = new Worker('/worker.mjs', { type: 'module' });
let ready = false, busy = false, revision = 0, timer, rendering = false;
let duration = 0, waveform, rate;
let frame, lastPaint = 0;

function label() {
  const playing = !audio.paused && !audio.ended;
  const resumable = !audio.ended && audio.currentTime > 0 && audio.currentTime < duration;
  $('#symbol').setAttribute('d', playing ? 'M4 3h4v14H4zM12 3h4v14h-4z' : 'M4 2L18 10 4 18Z');
  $('#play span').textContent = !ready ? t('Loading', '加载中') :
    rendering ? t('Rendering', '生成中') : playing ? t('Pause', '暂停') :
    resumable ? t('Resume', '继续') : t('Play', '播放');
  play.disabled = !ready || !duration;
}

function surface(canvas) {
  const w = canvas.clientWidth, h = canvas.clientHeight, dpr = devicePixelRatio;
  if (canvas.width !== Math.round(w*dpr) || canvas.height !== Math.round(h*dpr)) {
    canvas.width = Math.round(w*dpr);
    canvas.height = Math.round(h*dpr);
  }
  const c = canvas.getContext('2d');
  c.setTransform(dpr, 0, 0, dpr, 0, 0);
  c.clearRect(0, 0, w, h);
  return { c, w, h };
}

// The dot field responds to the amplitude around the playhead.
function signal(at = -1) {
  const { c, w, h } = surface($('#signal'));
  const columns = w < 240 ? 31 : 67, rows = w < 240 ? 10 : 15;
  const dx = w / columns, dy = h / (2 * rows + 1);
  const peaks = [[.12,.07,.16], [.31,.059,.53], [.49,.073,.99], [.63,.055,.35], [.74,.055,.72], [.89,.045,.27]];
  c.beginPath();
  for (let i = 0; i < columns; i++) {
    const x = i / (columns-1);
    let height = 0;
    for (const [center, spread, level] of peaks)
      height += level * Math.exp(-(((x-center)/spread)**2));
    height *= .92 + .11*Math.cos(i*2.3);
    if (at >= 0 && waveform) {
      const local = waveform[Math.floor((at + (x-.5)*.8)*rate / 128)] || 0;
      height = .32*height + .68*local*Math.sin(Math.PI*x);
    }
    for (let j = -rows; j <= rows; j++) {
      const radius = Math.min(dx,dy) * Math.min(.43, Math.max(j ? .067 : .22, (height*rows + 1 - Math.abs(j))*.18));
      const cx = (i+.5)*dx, cy = h*.5+j*dy;
      c.moveTo(cx+radius, cy);
      c.arc(cx, cy, radius, 0, 2*Math.PI);
    }
  }
  c.fill();
}

function stamp(sec) {
  return Math.floor(sec/60) + ':' + String(Math.floor(sec%60)).padStart(2, '0');
}

function draw() {
  const { c, w, h } = surface($('#wave'));
  const cursor = audio.ended ? duration : Math.min(duration, audio.currentTime);
  seek.value = duration ? cursor/duration : 0;
  seek.setAttribute('aria-valuetext', stamp(cursor));
  $('time').textContent = stamp(cursor) + ' / ' + stamp(duration);
  const bars = Math.floor(w / 4);
  for (let i = 0; i < bars; i++) {
    let peak = 0;
    if (waveform) {
      const step = waveform.length / bars;
      for (let k = Math.floor(i*step); k < (i+1)*step && k < waveform.length; k++)
        peak = Math.max(peak, waveform[k]);
    }
    const height = 2 + peak*(h-3);
    c.fillStyle = i < bars*seek.value ? '#000' : '#bcbcbc';
    c.fillRect(i*4, (h-height)/2, 2.5, height);
  }
  if (audio.paused || !reduced.matches) signal(audio.paused ? -1 : cursor);
}

function tick(now) {
  if (audio.paused) return;
  if (now-lastPaint > 40) {
    draw();
    lastPaint = now;
  }
  frame = requestAnimationFrame(tick);
}

audio.onplaying = () => {
  if (audio.paused) return;
  label();
  cancelAnimationFrame(frame);
  frame = requestAnimationFrame(tick);
};
audio.onpause = audio.onended = () => {
  if (!audio.paused) return;
  cancelAnimationFrame(frame);
  label();
  draw();
};
audio.onerror = () => {
  if (audio.error && duration) notice.textContent = errors.sound;
};

// Board captures are fetched only on request. Keep the editor's playback position.
let preview;
function stopPreview() {
  if (!preview) return;
  preview.audio.pause();
  preview.link.classList.remove('playing');
  preview.link.removeAttribute('aria-current');
  preview = null;
}
for (const link of document.querySelectorAll('.sample')) {
  link.onclick = event => {
    if (event.metaKey || event.ctrlKey || event.shiftKey || event.altKey) return;
    event.preventDefault();
    if (preview?.link === link) return stopPreview();
    stopPreview();
    audio.pause();
    const sample = new Audio(link.href);
    preview = { link, audio: sample };
    link.classList.add('playing');
    link.setAttribute('aria-current', 'true');
    sample.onended = () => { if (preview?.audio === sample) stopPreview(); };
    sample.play().catch(() => {
      if (preview?.audio !== sample) return;
      stopPreview();
      location.assign(link.href);
    });
  };
}

// Play the same WAV we offer for download as media, directly in the tap handler. On iOS
// a Web Audio context can advance silently while the ringer is off.
async function toggle() {
  if (play.disabled) return;
  if (!audio.paused) return audio.pause();
  stopPreview();
  notice.textContent = '';
  const id = revision;
  try {
    if (audio.ended || audio.currentTime >= duration) audio.currentTime = 0;
    await audio.play();
  } catch (error) {
    if (id !== revision || error.name === 'AbortError') return;
    notice.textContent = error.name === 'NotAllowedError' ? errors.blocked : errors.sound;
    return;
  }
  if (id === revision) window.umami?.track('audio_play');
}

function render() {
  if (!ready || busy || !rendering) return;
  const options = { voice: $('input[name=voice]:checked').value, speed: +speed.value, pitch: +pitch.value };
  busy = true;
  worker.postMessage({ id: revision, text: text.value, options });
}

function update() {
  revision++;
  clearTimeout(timer);
  notice.textContent = '';
  rendering = Boolean(text.value.trim());
  waveform = undefined;
  duration = 0;
  seek.disabled = true;
  if (download.href) {
    audio.pause();
    audio.removeAttribute('src');
    audio.load();
    URL.revokeObjectURL(download.href);
    download.removeAttribute('href');
  }
  label();
  draw();
  download.setAttribute('aria-disabled', 'true');
  $('#speedLabel').value = Number(speed.value).toFixed(2) + '×';
  $('#pitchLabel').value = pitch.value + ' Hz';
  $('#counter').textContent = text.value.length + ' / ' + text.maxLength;
  for (const button of document.querySelectorAll('[data-example]'))
    button.setAttribute('aria-pressed', String(examples[button.dataset.example].includes(text.value)));
  timer = setTimeout(render, 280);
}

function fail() {
  ready = false;
  play.disabled = true;
  $('#play span').textContent = t('Unavailable', '不可用');
  notice.textContent = errors.load;
}

worker.onerror = fail;
worker.onmessage = ({ data }) => {
  if (data.error === 'load') return fail();
  if (data.ready) {
    ready = true;
    label();
    return render();
  }
  busy = false;
  if (revision !== data.id) return render();
  rendering = false;
  if (data.error) {
    label();
    notice.textContent = errors[data.error] || errors.text;
    return;
  }
  const { pcm, file } = data;
  rate = data.rate;
  duration = pcm.length/rate;
  download.href = URL.createObjectURL(new Blob([file], {type: 'audio/wav'}));
  download.download = 'korntts-' + $('input[name=voice]:checked').value + '.wav';
  download.setAttribute('aria-disabled', 'false');
  waveform = new Float32Array(Math.ceil(pcm.length / 128));
  let max = 1;
  for (let i = 0; i < pcm.length; i++) {
    const amplitude = Math.abs(pcm[i]);
    waveform[i >> 7] = Math.max(waveform[i >> 7], amplitude);
    max = Math.max(max, amplitude);
  }
  for (let i = 0; i < waveform.length; i++) waveform[i] = Math.sqrt(waveform[i]/max);
  audio.src = download.href;
  seek.disabled = false;
  label();
  draw();
};

play.onclick = toggle;
download.addEventListener('click', () => {
  if (download.href) window.umami?.track('wav_download');
});
document.addEventListener('keydown', e => {
  if ((e.metaKey || e.ctrlKey) && e.key === 'Enter') {
    e.preventDefault();
    toggle();
  }
});
seek.oninput = () => {
  audio.currentTime = seek.value * duration;
  label();
  draw();
};
for (const button of document.querySelectorAll('[data-example]'))
  button.onclick = () => {
    const group = examples[button.dataset.example];
    text.value = group[(group.indexOf(text.value) + 1) % group.length];
    update();
  };
$('#shuffle').onclick = () => {
  remaining = remaining.filter(line => line !== text.value);
  if (!remaining.length) remaining = allExamples.filter(line => line !== text.value);
  const index = Math.floor(Math.random() * remaining.length);
  text.value = remaining.splice(index, 1)[0];
  window.umami?.track('example_shuffle');
  update();
};
$('#clear').onclick = () => { text.value = ''; update(); text.focus(); };
for (const control of document.querySelectorAll('textarea, .settings input'))
  control.addEventListener('input', update);
window.addEventListener('resize', draw);

// Safari can leave the caret under the keyboard after rotating the phone.
window.visualViewport?.addEventListener('resize', () => {
  if (document.activeElement !== text) return;
  requestAnimationFrame(() => {
    const view = window.visualViewport;
    if (document.activeElement !== text || view.scale !== 1 || view.height < text.offsetHeight) return;
    const box = text.getBoundingClientRect();
    if (box.top < 8 || box.bottom > view.height - 8)
      window.scrollBy(0, box.top - (view.height - box.height) / 2);
  });
});

const languages = $('.languages');
document.addEventListener('click', event => {
  if (!languages.contains(event.target)) languages.open = false;
});
document.addEventListener('keydown', event => {
  if (event.key === 'Escape' && languages.open) {
    languages.open = false;
    languages.querySelector('summary').focus();
  }
});

// Keep the draft for this tab's language change only.
const draft = 'korntts.languageDraft';
languages.addEventListener('click', event => {
  if (!event.target.closest('a') || event.metaKey || event.ctrlKey || event.shiftKey) return;
  try {
    sessionStorage.setItem(draft, JSON.stringify({
      text: allExamples.includes(text.value) ? null : text.value,
      speed: speed.value, pitch: pitch.value, voice: $('input[name=voice]:checked').value
    }));
  } catch { /* Storage is optional. */ }
});
try {
  const state = JSON.parse(sessionStorage.getItem(draft));
  sessionStorage.removeItem(draft);
  if (state) {
    text.value = state.text ?? text.defaultValue;
    speed.value = state.speed;
    pitch.value = state.pitch;
    for (const radio of document.querySelectorAll('input[name=voice]')) radio.checked = radio.value === state.voice;
  }
} catch { /* Keep the default example. */ }
update();
