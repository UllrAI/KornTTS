# Contributing

For a pronunciation issue, give the shortest example you can share publicly, the intended reading, output platform, preset, speed and pitch. Remove personal information. For a feature request, describe the class of inputs it should cover.

- Run `make test` for native changes. Add a counterexample and at least one new case with different words or numbers for front-end fixes. Avoid sentence-specific rules.
- Run `make test-wasm site` and `python3 tests/site.py` for engine or web changes. Update `web/korntts.wasm` from `build/korntts.wasm` using WASI SDK 35. Check the uncompressed byte counts and both READMEs.
- Follow the [listening protocol](docs/engine.md) for quality claims. A speed, weight or pronunciation improvement can have acoustic costs.
- Keep code changes separate from fitted parameters. Do not submit recordings, proprietary weights, credentials or private text. Document the provenance and license of any new data.

The original source is Apache-2.0. Separate [research terms](MODEL-LICENSE) apply to the model. See [NOTICE](NOTICE).
