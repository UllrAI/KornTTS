import assert from 'node:assert/strict';
import { readFileSync, mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { execFileSync } from 'node:child_process';
import { loadKorn, wav, wavBlob } from '../wasm/korntts.mjs';

const engine = await loadKorn(readFileSync('build/korntts.wasm'));
assert.equal(engine.sampleRate, 24000);
assert.ok(engine.bytes < 300000, 'WASM size budget exceeded');
for (const bad of ['', '\0', '🌧️', 'a'.repeat(4097)]) assert.throws(() => engine.speak(bad));
for (const options of [{ voice: 'invalid' }, { pitch: 310 }, { speed: 0.5 }])
  assert.throws(() => engine.speak('hello', options));

const dir = mkdtempSync(join(tmpdir(), 'korn-'));
const lines = ['你的耳机放在哪儿了？', 'The river is quiet tonight.',
  '请用 English 读一遍。Welcome home!', '图片占用 1.25 MB，视频用了 2 GB。',
  '更新完成。16 new items are ready. 还有百分之五。',
  '这是一个hands-free设备。请接好U.S.B.接口。'];
try {
  const baseline = engine.speak(lines[0]);
  assert.deepEqual(baseline, engine.speak(lines[0], { voice: 'child' }));
  for (const voice of ['female', 'male', 'child']) {
    for (const [i, text] of lines.entries()) {
      const speed = [1, 0.85, 1.2, 1, 0.7, 1.6][i];
      const path = join(dir, voice + i + '.wav');
      execFileSync('./build/korntts', ['--voice', voice, '--speed', String(speed), text, path]);
      const ref = readFileSync(path);
      const audio = engine.speak(text, {voice, speed});
      const bytes = wav(audio);
      assert.deepEqual(bytes.slice(0, 44), new Uint8Array(ref.subarray(0, 44)));
      let power = 0, cross = 0, energy = 0;
      for (let j = 0; j < audio.length; j++) {
        const x = ref.readInt16LE(44 + j * 2);
        power += x * x;
        energy += audio[j] * audio[j];
        cross += x * audio[j];
      }
      const correlation = cross / Math.sqrt(power * energy);
      console.log(voice, i, audio.length, correlation.toFixed(5));
      assert.ok(correlation > 0.98, 'Native / WASM PCM drift');
    }
  }
  assert.deepEqual(engine.speak(lines[0]), baseline);
} finally {
  rmSync(dir, { recursive: true });
}

// A language switch well after a sentence boundary must still affect the
// entire utterance. Compare every sample, including the inter-phrase pauses.
const passage = lines.join('\n') + ' The last word is here.';
for (const voice of ['child', 'female', 'male']) {
  const options = { voice, speed: 1.25, pitch: 210 };
  const expected = engine.speak(passage, options);
  const parts = [];
  let end = 0, previous = 0;
  for (const { pcm, progress } of engine.stream(passage, options)) {
    assert.ok(progress > previous && progress <= 1);
    previous = progress;
    assert.deepEqual(pcm, expected.subarray(end, end + pcm.length));
    end += pcm.length;
    parts.push(new Blob([pcm]));
  }
  assert.ok(parts.length > 1);
  assert.equal(previous, 1);
  assert.equal(end, expected.length);
  const file = wavBlob(parts, engine.sampleRate);
  assert.deepEqual(new Uint8Array(await file.arrayBuffer()), wav(expected, engine.sampleRate));
}

const interrupted = engine.stream(passage);
assert.ok(interrupted.next().value.progress < 1);
assert.throws(() => engine.speak('Hi'), /busy/);
assert.throws(() => engine.stream('Hi').next(), /busy/);
interrupted.return();
assert.throws(() => engine.stream('🌧️').next(), /text/);
const decorated = '🌧️Hello. 👨‍👩‍👧‍👦今天★见！✨';
const clean = 'Hello. 今天见！';
assert.deepEqual(engine.speak(decorated), engine.speak(clean));
assert.deepEqual([...engine.stream(decorated)], [...engine.stream(clean)]);
assert.throws(() => wavBlob([{ size: 0xffffffff }]), /wavSize/);

// Exercise both old limits with the same passage. The final phrase must be
// complete and have no extra silence after it.
const sentence = '雨停了，我们出去走走吧。';
const article = (sentence + '🌧️').repeat(130);
assert.throws(() => engine.speak(article), /length/);
const parts = [];
let last;
for (const { pcm, progress } of engine.stream(article)) {
  parts.push(new Blob([pcm]));
  if (progress === 1) last = pcm;
}
assert.equal(parts.length, 130);
assert.deepEqual(last, engine.speak(sentence));
const recording = wavBlob(parts, engine.sampleRate);
assert.ok(recording.size > 44 + 300 * 2 * engine.sampleRate);
const header = new DataView(await recording.slice(0, 44).arrayBuffer());
assert.equal(header.getUint32(4, true), recording.size - 8);
assert.equal(header.getUint32(40, true), recording.size - 44);
console.log(parts.length, 'phrases in a', recording.size, 'byte WAV');

const examples = JSON.parse(readFileSync('web/examples.json', 'utf8'));
const sentences = Object.values(examples).flat();
assert.equal(sentences.length, new Set(sentences).size);
assert.ok(examples.zh.every(s => !/[A-Za-z]/.test(s)));
assert.ok(examples.en.every(s => !/\p{Script=Han}/u.test(s)));
for (const voice of ['female', 'male', 'child']) {
  for (const line of sentences) {
    const pcm = engine.speak(line, { voice });
    assert.ok(pcm.length > engine.sampleRate && pcm.some(sample => Math.abs(sample) > 500));
  }
}
console.log(sentences.length, 'examples checked in three voices');
