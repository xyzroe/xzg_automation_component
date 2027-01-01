# Changelog

All notable changes to this component are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses [Semantic Versioning](https://semver.org/).

## [Unreleased]

## [0.5.2] - 2027-01-01

### Fixed

- The status of a running rule carries `run` and the trigger trace (`tt`/`tc`) during the run, not only after it (#14).

## [0.5.1] - 2027-01-01

### Fixed

- `au_compile()` transient heap peak (#9): the rules are parsed one at a time (cJSON per value, the whole-file tree is
  never built), the string pool grows on demand up to `l->pool` and the node array grows in small steps instead of
  doubling. 16 rules (AU_LIMITS_SMALL): peak 31.3 KB -> 13.3 KB (ESP32 terms), compiled set unchanged (6646 B,
  byte-identical), same errors and paths. New host test `test_heap` (peak, no growth with file size, no leaks on
  error and out-of-memory paths).

## [0.5.0] - 2026-12-31

### Added

- Gateway device `gw`: trigger `{"t":"gw","key":K,<comparator>,"for"?}` and condition `{"c":"gw","key":K,<comparator>}`,
  keys `temp` (board), `temp2` (1-Wire), `eth`, `wlan`, `ap`, `mqtt`, `vpn`. Comparators and `for` work exactly as for a
  Zigbee value; an absent sensor has no value (condition false). No block bit. Event kind `AU_K_GW` (key, val / old text).
- Port member `gw_get(key, out, n)` (text, like `zb_get`); its value shows in `au_engine_check()`.
- Trace: `"tt"` (matched trigger) and `"tc"` (first false condition) in `au_engine_status_json()`, stored in the former
  padding of the rule (size unchanged, checked by a static assert).
- `au_engine_check()`: dry run of one rule's conditions with the values read, nested `any` / `not`.

### Fixed

- A rule's run counter (`runs`, with `last`, `res` and the trace) is kept on save only when the rule with that id has the
  same logic (mode, triggers, conditions, actions). A changed, replaced or deleted-and-recreated rule starts at zero
  (xyzroe/XZG#357). Rename and enable/disable do not count as a change. Signature computed at swap, no extra RAM.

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
