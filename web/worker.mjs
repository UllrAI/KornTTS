import { loadKorn, wav } from './korntts.mjs';

let engine;
try {
  engine = await loadKorn();
  self.postMessage({ ready: true });
} catch {
  self.postMessage({ error: 'load' });
}

self.onmessage = ({ data: { id, text, options } }) => {
  try {
    const pcm = engine.speak(text, options);
    const file = wav(pcm, engine.sampleRate);
    self.postMessage({ id, pcm, file, rate: engine.sampleRate }, [pcm.buffer, file.buffer]);
  } catch (error) {
    self.postMessage({ id, error: error.message });
  }
};
