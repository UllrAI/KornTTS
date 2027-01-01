import { wavBlob } from './korntts.mjs';

// Keep PCM in immutable Blob parts. Only the next few phrases need decoded
// float buffers, even while listening to an entire book.
export class Player {
  constructor(audio, change, fail) {
    this.audio = audio;
    this.change = change;
    this.fail = fail;
    this.rate = 24000;
    this.clear();
    audio.onended = () => {
      if (!this.live && audio.ended) this.change();
    };
    audio.onplaying = () => this.change();
    audio.onpause = () => {
      if (audio.paused) {
        this.stopLive();
        this.change();
      }
    };
    audio.onerror = () => {
      if (audio.error && this.length) this.fail(audio.error);
    };
  }

  clear() {
    this.pause();
    if (this.url) {
      this.audio.removeAttribute('src');
      this.audio.load();
      URL.revokeObjectURL(this.url);
    }
    this.url = null;
    this.parts = [];
    this.length = this.offset = 0;
  }

  get duration() { return this.length / this.rate; }
  get paused() { return this.audio.paused; }

  get time() {
    if (this.audio.hasAttribute('src')) return this.audio.ended ? this.duration : this.audio.currentTime;
    const q = this.live?.queue;
    if (!q || q.origin === null) return this.offset;
    const now = this.live.context.currentTime - q.origin;
    return Math.max(this.offset, Math.min(q.end / this.rate, now));
  }

  append(pcm, final) {
    const blob = new Blob([pcm]);
    this.parts.push({ start: this.length, blob });
    this.length += pcm.length;
    if (final) {
      this.url = URL.createObjectURL(wavBlob(this.parts.map(p => p.blob), this.rate));
      if (!this.live) this.useFile();
    }
    this.fill();
  }

  useFile() {
    this.audio.src = this.url;
    if (this.offset) this.audio.currentTime = this.offset;
  }

  stopLive() {
    const live = this.live;
    if (!live) return;
    this.offset = this.time;
    this.live = null;
    this.audio.srcObject = null;
    for (const track of live.output.stream.getTracks()) track.stop();
    live.context.close().catch(() => {});
    if (this.url) this.useFile();
  }

  pause() {
    this.audio.pause();
    if (this.live) {
      // Replacing srcObject can discard the pending native pause event.
      this.stopLive();
      this.change();
    }
  }

  async play() {
    if (this.url && this.time >= this.duration) this.seek(0);
    if (this.url) return this.audio.play();
    // Keep the native media route during live playback, including on iOS.
    // Unlock both the media element and context synchronously with the tap.
    const context = new AudioContext();
    let output;
    try {
      output = context.createMediaStreamDestination();
      this.audio.srcObject = output.stream;
    } catch (error) {
      await context.close();
      throw error;
    }
    const live = this.live = { context, output };
    try {
      await Promise.all([context.resume(), this.audio.play()]);
      if (this.live === live) this.seek(this.offset);
    } catch (error) {
      if (this.live !== live) return;
      this.pause();
      throw error;
    }
  }

  seek(seconds) {
    this.offset = Math.max(0, Math.min(seconds, this.duration));
    if (this.audio.hasAttribute('src')) {
      this.audio.currentTime = this.offset;
      return;
    }
    const live = this.live;
    if (!live) return;
    if (live.queue) for (const node of live.queue.nodes) node.stop();
    const end = Math.round(this.offset * this.rate);
    let index = 0;
    while (index < this.parts.length && this.parts[index].start + this.parts[index].blob.size / 2 <= end)
      index++;
    live.queue = { index, end, origin: null, nodes: new Set() };
    this.fill();
  }

  async fill() {
    const q = this.live?.queue;
    if (!q || q.reading) return;
    const { context, output } = this.live;
    q.reading = true;
    try {
      while (q.nodes.size < 3 && q.index < this.parts.length) {
        const { start, blob } = this.parts[q.index++];
        const pcm = new Int16Array(await blob.arrayBuffer());
        if (this.live?.queue !== q) return;
        const buffer = context.createBuffer(1, pcm.length, this.rate);
        const data = buffer.getChannelData(0);
        for (let i = 0; i < pcm.length; i++) data[i] = pcm[i] / 32768;
        const node = context.createBufferSource();
        node.buffer = buffer;
        node.connect(output);
        // Use the sample clock, never an ended event, for the next start time.
        // After an underrun, resume at the first unplayed sample.
        const at = q.end / this.rate;
        if (q.origin === null || q.origin + at < context.currentTime) {
          this.offset = at;
          q.origin = context.currentTime + .04 - at;
        }
        node.start(q.origin + at, (q.end - start) / this.rate);
        q.end = start + pcm.length;
        q.nodes.add(node);
        node.onended = () => {
          q.nodes.delete(node);
          if (this.live?.queue === q) this.fill();
        };
      }
      if (this.url && !q.nodes.size && q.end === this.length) {
        // Let the media element drain its output buffer before disconnecting.
        setTimeout(() => {
          if (this.live?.queue !== q) return;
          this.pause();
        }, 200);
      }
    } catch (error) {
      if (this.live?.queue === q) {
        this.pause();
        this.fail(error);
      }
    } finally {
      q.reading = false;
    }
  }
}
