import { loadKorn } from './korntts.mjs';

let engine, job;
try {
  engine = await loadKorn();
  self.postMessage({ ready: true, rate: engine.sampleRate });
} catch {
  self.postMessage({ error: 'load' });
}

function release() {
  job?.stream.return();
  job = null;
}

// Pull one phrase at a time. An edit can cancel the rest of a long article
// between calls, and a backgrounded page never builds up a queue of messages.
self.onmessage = ({ data: { id, text, options, cancel } }) => {
  if (!engine) return;
  try {
    if (text !== undefined) {
      release();
      job = { id, stream: engine.stream(text, options) };
    }
    if (job?.id !== id) return;
    if (cancel) return release();
    const { pcm, progress } = job.stream.next().value;
    if (progress === 1) release();
    self.postMessage({ id, pcm, progress }, [pcm.buffer]);
  } catch (error) {
    release();
    self.postMessage({ id, error: error.message });
  }
};
