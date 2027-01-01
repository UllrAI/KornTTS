import { Player } from './player.mjs';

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
  memory: t('Not enough memory. Try a shorter passage.', '设备内存不足，请分篇生成。'),
  wavSize: t('This recording is too large for one WAV. Split it into shorter passages.', '录音超出单个 WAV 的容量，请分篇导出。'),
  stream: t('Live playback unavailable. Tap Play when the WAV is ready.', '暂时无法边生成边播放，生成完成后可点播放。'),
  text: '', // No speakable units. Leave the controls idle as for empty input.
  blocked: t('Playback was blocked. Tap Play to try again.', '浏览器阻止了播放，请再点一次播放。'),
  sound: t('Playback unavailable. You can still save the WAV.', '无法播放，仍可下载 WAV 文件。')
};
const reduced = matchMedia('(prefers-reduced-motion: reduce)');
const worker = new Worker('/worker.mjs', { type: 'module' });
let ready = false, revision = 0, timer, rendering = false, active = false;
const player = new Player(audio, changed, playbackError);
const progress = $('#progress');
const writer = new Intl.NumberFormat(zh ? 'zh-CN' : 'en-US');
let waveform = new Uint16Array(4096), peaks = 0, maxPeak = 1;
let heights = [], dirty = true;
let frame, lastPaint = 0;

function label() {
  const playing = !player.paused;
  const resumable = player.time > 0 && player.time < player.duration;
  $('#symbol').setAttribute('d', playing ? 'M4 3h4v14H4zM12 3h4v14h-4z' : 'M4 2L18 10 4 18Z');
  $('#play span').textContent = !ready ? t('Loading', '加载中') :
    playing ? t('Pause', '暂停') :
    resumable ? t('Resume', '继续') : t('Play', '播放');
  play.disabled = !ready || (!player.length && !rendering);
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
  const lobes = [[.12,.07,.16], [.31,.059,.53], [.49,.073,.99], [.63,.055,.35], [.74,.055,.72], [.89,.045,.27]];
  c.beginPath();
  for (let i = 0; i < columns; i++) {
    const x = i / (columns-1);
    let height = 0;
    for (const [center, spread, level] of lobes)
      height += level * Math.exp(-(((x-center)/spread)**2));
    height *= .92 + .11*Math.cos(i*2.3);
    if (at >= 0 && peaks) {
      const index = Math.floor((at + (x-.5)*.8)*player.rate / 256);
      const local = index >= 0 && index < peaks ? Math.sqrt(waveform[index] / maxPeak) : 0;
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

// Retain one peak per 256 samples. Recompute the display bars only when
// audio arrives or the canvas changes size, not on every playback frame.
function addPeaks(pcm) {
  const length = Math.ceil((player.length + pcm.length) / 256);
  if (length > waveform.length) {
    const next = new Uint16Array(Math.max(length, waveform.length * 2));
    next.set(waveform);
    waveform = next;
  }
  for (let i = 0; i < pcm.length; i++) {
    const k = (player.length + i) >>> 8;
    const a = Math.abs(pcm[i]);
    waveform[k] = Math.max(waveform[k], a);
    maxPeak = Math.max(maxPeak, a);
  }
  peaks = length;
  dirty = true;
}

function draw() {
  const { c, w, h } = surface($('#wave'));
  const duration = player.duration;
  const cursor = Math.min(duration, player.time);
  seek.value = duration ? cursor/duration : 0;
  seek.setAttribute('aria-valuetext', stamp(cursor));
  $('time').textContent = stamp(cursor) + ' / ' + stamp(duration);
  const bars = Math.floor(w / 4);
  if (dirty || heights.length !== bars) {
    heights = new Array(bars);
    const step = peaks / bars;
    for (let i = 0; i < bars; i++) {
      let peak = 0;
      for (let k = Math.floor(i*step); k < (i+1)*step && k < peaks; k++)
        peak = Math.max(peak, waveform[k]);
      heights[i] = Math.sqrt(peak / maxPeak);
    }
    dirty = false;
  }
  for (let i = 0; i < bars; i++) {
    const height = 2 + heights[i]*(h-3);
    c.fillStyle = i < bars*seek.value ? '#000' : '#bcbcbc';
    c.fillRect(i*4, (h-height)/2, 2.5, height);
  }
  if (player.paused || !reduced.matches) signal(player.paused ? -1 : cursor);
}

function tick(now) {
  if (player.paused) return;
  if (now-lastPaint > 40) {
    draw();
    lastPaint = now;
  }
  frame = requestAnimationFrame(tick);
}

function changed() {
  cancelAnimationFrame(frame);
  label();
  draw();
  if (!player.paused) frame = requestAnimationFrame(tick);
}

function playbackError(error) {
  notice.textContent = error.name === 'NotAllowedError' ? errors.blocked :
    rendering ? errors.stream : errors.sound;
  changed();
}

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
    player.pause();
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

async function toggle() {
  if (play.disabled) return;
  if (!player.paused) return player.pause();
  stopPreview();
  notice.textContent = '';
  const id = revision;
  try {
    await player.play();
    if (id === revision && !player.paused) window.umami?.track('audio_play');
  } catch (error) {
    if (id === revision && error.name !== 'AbortError') playbackError(error);
  }
}

function render() {
  if (!ready || active || !rendering) return;
  const options = { voice: $('input[name=voice]:checked').value, speed: +speed.value, pitch: +pitch.value };
  active = true;
  worker.postMessage({ id: revision, text: text.value.replaceAll('\0', ' '), options });
}

function clearOutput() {
  if (active) worker.postMessage({ id: revision, cancel: true });
  active = rendering = false;
  progress.textContent = '';
  download.removeAttribute('href');
  download.setAttribute('aria-disabled', 'true');
  seek.disabled = true;
  player.clear();
  waveform = new Uint16Array(4096);
  peaks = 0;
  maxPeak = 1;
  dirty = true;
}

function update() {
  clearTimeout(timer);
  clearOutput();
  revision++;
  notice.textContent = '';
  rendering = Boolean(text.value.trim());
  if (rendering) progress.textContent = t('Generating…', '生成中…');
  $('#speedLabel').value = Number(speed.value).toFixed(2) + '×';
  $('#pitchLabel').value = pitch.value + ' Hz';
  const count = writer.format(text.value.length);
  $('#counter').textContent = t(count + (text.value.length === 1 ? ' char' : ' chars'), count + ' 字');
  for (const button of document.querySelectorAll('[data-example]'))
    button.setAttribute('aria-pressed', String(examples[button.dataset.example].includes(text.value)));
  changed();
  if (rendering) timer = setTimeout(render, 280);
}

function fail(error = 'load') {
  if (error === 'load') ready = false;
  clearOutput();
  revision++;
  notice.textContent = errors[error] ?? t('Could not generate audio.', '语音生成失败。');
  changed();
}

worker.onerror = () => fail();
worker.onmessage = ({ data }) => {
  if (data.error === 'load') return fail();
  if (data.ready) {
    ready = true;
    player.rate = data.rate;
    label();
    return render();
  }
  if (revision !== data.id || !active) return;
  if (data.error) return fail(data.error);
  const final = data.progress === 1;
  try {
    addPeaks(data.pcm);
    player.append(data.pcm, final);
  } catch (error) {
    return fail(error.message === 'wavSize' ? 'wavSize' : 'memory');
  }
  seek.disabled = false;
  if (final) {
    active = rendering = false;
    progress.textContent = '';
    download.href = player.url;
    download.download = 'korntts-' + $('input[name=voice]:checked').value + '.wav';
    download.setAttribute('aria-disabled', 'false');
  } else {
    const percent = Math.floor(data.progress * 100);
    if (percent) progress.textContent = t('Generating ', '生成中 ') + percent + '%';
    worker.postMessage({ id: revision });
  }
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
  player.seek(seek.value * player.duration);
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
