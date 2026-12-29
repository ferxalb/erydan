# Changelog

## v0.0.1

First public release. The compiler uses [EryIR 14](docs/internals/ir.md).

- Classic and 2026 edition source, with type inference, modules, generics, checked integer arithmetic, owned buffers and exclusive loans.
- Reference interpreter, C and native backends, and import-free WebAssembly modules. Native artifacts pass an independent witness. See [host and target support](docs/internals/targets.md).
- Standard library for streams, files, TCP, HTTP and JSON. The web API includes typed JSON models, bounded streaming and supervised workers on supported backends.
- Fast searches and counts over bytes, with `text::count_words` and `text::find_pair` among them. See [text](docs/language/text.md).
- Project creation, formatting, tests, versioned JSON output and VS Code support. See [projects](docs/projects.md) and the [CLI reference](docs/cli.md).
- Relocatable release archives and signature-checked updates. See [installation](docs/installation.md) and the [security model](docs/security-model.md).

Erydan is experimental. Start with the [quickstarts](docs/quickstarts.md).
