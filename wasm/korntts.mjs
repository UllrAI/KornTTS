// The wasm + this module run in browsers, Workers and Node.js 20+.
const presets = ['female', 'male', 'child'];

export async function loadKorn(source = new URL('./korntts.wasm', import.meta.url)) {
  const bytes = source instanceof URL || typeof source === 'string'
    ? await fetch(source).then(r => {
        if (!r.ok) throw new Error('Failed to load KornTTS (' + r.status + ')');
        return r.arrayBuffer();
      })
    : source;
  const { instance } = await WebAssembly.instantiate(bytes, {
    wasi_snapshot_preview1: {
      // wasi-libc initializes a stack guard once. No filesystem or network imports.
      random_get(address, length) {
        crypto.getRandomValues(new Uint8Array(api.memory.buffer, address, length));
        return 0;
      }
    }
  });
  const api = instance.exports;
  api._initialize();
  const encoder = new TextEncoder();
  let streaming = false;
  function validate(text, { voice = 'child', speed = 1, pitch = 225 } = {}) {
    if (streaming) throw new Error('busy');
    if (typeof text !== 'string' || !text.trim() || text.includes('\0')) throw new TypeError('text');
    if (!presets.includes(voice) || !(speed >= 0.6 && speed <= 1.6 && pitch >= 160 && pitch <= 300))
      throw new RangeError('options');
    return [presets.indexOf(voice), speed, pitch];
  }
  function check(n) {
    if (n <= 0) throw new RangeError(n === -3 ? 'memory' : n === -2 ? 'length' : 'text');
    return n;
  }
  function samples(n) {
    // Memory may have grown, and the next phrase will reuse this region.
    return new Int16Array(api.memory.buffer, api.samples(), check(n)).slice();
  }
  return {
    sampleRate: api.rate(),
    bytes: bytes.byteLength,
    speak(text, options) {
      const args = validate(text, options);
      const input = new Uint8Array(api.memory.buffer, api.input(), api.capacity());
      const { read, written } = encoder.encodeInto(text, input);
      if (read !== text.length) throw new RangeError('length');
      return samples(api.speak(written, ...args));
    },
    *stream(text, options) {
      const args = validate(text, options);
      streaming = true;
      try {
        const utf8 = encoder.encode(text);
        const ptr = api.reserve(utf8.length);
        if (!ptr) throw new RangeError('memory');
        new Uint8Array(api.memory.buffer, ptr, utf8.length).set(utf8);
        const count = check(api.begin(utf8.length, ...args));
        while (api.position() < count) {
          const pcm = samples(api.next());
          yield { pcm, progress: api.position() / count };
        }
      } finally {
        api.reset();
        streaming = false;
      }
    }
  };
}

function wavHeader(bytes, sampleRate) {
  if (bytes > 0xffffffff - 36) throw new RangeError('wavSize');
  const file = new ArrayBuffer(44);
  const view = new DataView(file);
  const header = new Uint8Array(file);
  const tag = (i, s) => header.set(new TextEncoder().encode(s), i);
  const u32 = (i, n) => view.setUint32(i, n, true);
  tag(0, 'RIFF');
  u32(4, bytes + 36);
  tag(8, 'WAVEfmt ');
  u32(16, 16);
  view.setUint16(20, 1, true);
  view.setUint16(22, 1, true);
  u32(24, sampleRate);
  u32(28, sampleRate * 2);
  view.setUint16(32, 2, true);
  view.setUint16(34, 16, true);
  tag(36, 'data');
  u32(40, bytes);
  return header;
}

// Blob parts share the original PCM storage. Only the header is new.
export function wavBlob(parts, sampleRate = 24000) {
  const bytes = parts.reduce((n, part) => n + part.size, 0);
  return new Blob([wavHeader(bytes, sampleRate), ...parts], { type: 'audio/wav' });
}

export function wav(pcm, sampleRate = 24000) {
  const header = wavHeader(pcm.byteLength, sampleRate);
  const file = new ArrayBuffer(44 + pcm.byteLength);
  new Uint8Array(file).set(header);
  const view = new DataView(file);
  for (let i = 0; i < pcm.length; i++) view.setInt16(44 + i * 2, pcm[i], true);
  return new Uint8Array(file);
}
