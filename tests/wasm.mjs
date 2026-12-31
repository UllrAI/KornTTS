import assert from 'node:assert/strict';
import { readFileSync, mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { execFileSync } from 'node:child_process';
import { loadKorn, wav } from '../wasm/korntts.mjs';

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
