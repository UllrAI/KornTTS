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
  return {
    sampleRate: api.rate(),
    bytes: bytes.byteLength,
    speak(text, { voice = 'female', speed = 1, pitch = 225 } = {}) {
      if (typeof text !== 'string' || !text.trim() || text.includes('\0')) throw new TypeError('text');
      if (!presets.includes(voice) || !(speed >= 0.6 && speed <= 1.6 && pitch >= 160 && pitch <= 300))
        throw new RangeError('options');
      const input = new Uint8Array(api.memory.buffer, api.input(), api.capacity());
      const { read, written } = encoder.encodeInto(text, input);
      if (read !== text.length) throw new RangeError('length');
      const n = api.speak(written, presets.indexOf(voice), speed, pitch);
      if (n <= 0) throw new RangeError(n === -2 ? 'length' : 'text');
      // Memory may have grown, and a later call will reuse this region.
      return new Int16Array(api.memory.buffer, api.samples(), n).slice();
    }
  };
}

export function wav(pcm, sampleRate = 24000) {
  const file = new ArrayBuffer(44 + pcm.byteLength);
  const view = new DataView(file);
  const header = new Uint8Array(file);
  const tag = (i, s) => header.set(new TextEncoder().encode(s), i);
  const u32 = (i, n) => view.setUint32(i, n, true);
  tag(0, 'RIFF');
  u32(4, file.byteLength - 8);
  tag(8, 'WAVEfmt ');
  u32(16, 16);
  view.setUint16(20, 1, true);
  view.setUint16(22, 1, true);
  u32(24, sampleRate);
  u32(28, sampleRate * 2);
  view.setUint16(32, 2, true);
  view.setUint16(34, 16, true);
  tag(36, 'data');
  u32(40, pcm.byteLength);
  for (let i = 0; i < pcm.length; i++) view.setInt16(44 + i * 2, pcm[i], true);
  return new Uint8Array(file);
}
