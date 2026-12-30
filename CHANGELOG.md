# Changelog

All notable changes to this component are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses [Semantic Versioning](https://semver.org/).

## [Unreleased]

## [0.5.0] - 2026-12-30

### Added

- Triggers `button` (`press` click / double / long), `temp` (board or 1-Wire, `gt`/`lt` with hysteresis and `for`) and
  `link` (primary interface `eth` / `wifi`); event kinds `AU_K_BUTTON`, `AU_K_TEMP`, `AU_K_LINK` appended (old numbers kept).
- Condition `temp` (`gt`/`lt`/`ge`/`le`, false without a sensor) and actions `led`, `night`, `mqtt_reconnect`.
- Block bit `AU_BLK_HW` (button, temp, led, night); `AU_BLK_ALL` is 0x7F now. `mqtt_reconnect` is under `AU_BLK_MQTT`.
- Port members `temp_get`, `led`, `night`, `mqtt_reconnect`; `au_button_presses()` for the glue.
- Trace: `"tt"` (matched trigger) and `"tc"` (first false condition) in `au_engine_status_json()`, stored in the former
  padding of the rule (size unchanged, checked by a static assert).
- `au_engine_check()`: dry run of one rule's conditions with the values read, nested `any` / `not`.

### Changed

- **Breaking (port):** `state(rule, res)` is `state(rule, res, tt, tc)` now.

## [0.4.2] - 2026-12-29

### Fixed

- `eq` / `ne` with `true` / `false` against a number (BLE on/off values read 1/0): a BLE condition on an on/off value never held.

## [0.4.1] - 2026-12-29

### Fixed

- The "action cap" log line always said 20/s; it names the cap in use now.

## [0.4.0] - 2026-12-29

### Added

- `au_engine_tune()` / `au_engine_tune_get()`: the per-rule rate limit (runs, window, off time) and the global action
  cap are runtime settings now (`au_tune_t`, 0 = default, values clamped: runs 1-100, window 1-255 s, off 1-3600 s,
  cap 1-100/s). Defaults unchanged (10 runs / 10 s -> off 60 s, 20 actions/s). The rate-limit log line names the off time.

## [0.3.0] - 2026-12-29

### Added

- `ir` condition: the assumed state of an IR virtual device (`{"c":"ir","dev":32,"key":"mode","eq":"cool"}`; air conditioner
  `on mode temp fan swing`, fan `on speed osc`). New port member `ir_get` (NULL = always false). The state is the last command
  sent, there is no feedback from the appliance; a condition only (no trigger, `chg`/`cross` refused). SCHEMA.md.

## [0.2.1] - 2026-12-29

### Fixed

- Loop guard: an echo of a rule's `zb` set blocked every rule that has any `zb` action on that device, so "turn it off 2 min after
  another rule turned it on" never ran. Now only the rule that made the last set of the device is skipped (SCHEMA C4).
- `queued`: the pending runs used the event of the last trigger (`{{val}}` of the 3rd message for both); each pending run keeps
  its own event now and a third pending event is dropped.
- Sunrise / sunset times were cached for the day: new coordinates (or a new time zone) took effect only the next day.
- Actions skipped by the global cap of 20 actions/s were silent: logged once per run, rule result `err:limit`.

Found on hardware (XZG T-ETH-Lite, PR #291). Host tests for each.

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
