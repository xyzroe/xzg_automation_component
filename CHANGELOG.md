# Changelog

All notable changes to this component are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses [Semantic Versioning](https://semver.org/).

## [Unreleased]

## [0.2.0] - 2026-12-29

### Added

- `ir` action on an IR virtual device: `{"a":"ir","dev":32,"set":{"mode":"cool","temp":23}}` (air conditioner / fan state) or
  `{"a":"ir","dev":31,"k":"power"}` (key of a remote or fan). Checked at load (id, key id, known `set` fields, plain values), sent as the
  IR commands `set` / `press` through the existing `au_port_t.ir_cmd`; no port change. Host tests for parse errors and dispatch.

## [0.1.0] - 2026-12-28

### Added

- First release, moved out of the XZG firmware. Rule engine for trigger -> condition -> action rules in JSON (format version 1, see
  `SCHEMA.md`): Zigbee, BLE, IR, radio, MQTT, time / sunrise / sunset, interval, boot, network and heap triggers; conditions with
  `any` / `not`; actions with `wait`, variables, rule chaining and `else` branches; run modes `single` / `restart` / `queued`.
- Per-rule rate limit (10 runs in 10 s -> off for 60 s), global action cap (20/s), chaining depth limit and status JSON.
- Platform vtable `au_port_t`: the engine has no ESP-IDF, FreeRTOS or application dependency and runs on the host.
- Host tests with ASan / UBSan and a fuzz pass, `examples/basic`, CI for both.
