# Contributing

- Open an issue before larger changes.
- Use Conventional Commit messages (`feat:`, `fix:`, `docs:`, `refactor:`, `test:`, `chore:`).
- The component must not depend on the application: no includes from the host project, integration only through `include/`.
- Run the host tests before sending a change: `sh host_test/run.sh`. Add a test for new logic that does not need hardware.
- Build the example: `cd examples/basic && idf.py set-target esp32s3 && idf.py build` (and `esp32`).
- The rule format is a contract: a change needs an update of [SCHEMA.md](SCHEMA.md) and of `schema/example.json`.
- Describe changes that users notice in [CHANGELOG.md](CHANGELOG.md) under `[Unreleased]`.
- Contributions are licensed under the component license (GPL-3.0).
