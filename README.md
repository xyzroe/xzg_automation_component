<div align="center">

# xzg_automation_component

**Trigger -> condition -> action rule engine for ESP-IDF. JSON rules with Zigbee, BLE, IR, MQTT, time and sunrise blocks, rate limits and loop guards. Pure C, runs on the host.**

<a href="https://github.com/xyzroe/xzg_automation_component/releases"><img src="https://img.shields.io/github/v/release/xyzroe/xzg_automation_component" alt="GitHub version"></img></a>
<a href="https://github.com/xyzroe/xzg_automation_component/actions/workflows/ci.yml"><img src="https://img.shields.io/github/actions/workflow/status/xyzroe/xzg_automation_component/ci.yml?label=ci" alt="CI"></img></a>
<a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL--3.0-orange" alt="License"></img></a>
<a href="https://github.com/espressif/esp-idf"><img src="https://img.shields.io/badge/ESP--IDF-%E2%89%A5%206.1-red" alt="ESP-IDF"></img></a>
<a href="https://github.com/xyzroe/xzg_automation_component/issues"><img src="https://img.shields.io/github/issues/xyzroe/xzg_automation_component" alt="GitHub Issues"></img></a>

</div>

## 📖 About

`xzg_automation_component` (component `xzg_automation`) compiles a JSON rule file into one heap block and runs it: triggers start a rule,
conditions decide between `do` and `else`, actions run in order with `wait` steps in between. It is written for the
[XZG firmware](https://github.com/xyzroe/XZG), but has **no dependency on the application** and none on FreeRTOS or ESP-IDF APIs: C99,
libc and cJSON only. The application feeds events in and supplies the platform through a function table (`au_port_t`).

## ⭐ Features

- Triggers: Zigbee value / action / availability / network, BLE value with crossing and hold time, IR code or preset, radio events,
  MQTT message (with `+` / `#` and JSON field), MQTT connection, time of day, sunrise / sunset with offset, interval, boot, network, heap, device button,
  board / 1-Wire temperature with hysteresis, primary network interface (Ethernet / Wi-Fi).
- Conditions: the same sources plus time windows, weekdays, variables, rule state, temperature, `any` and `not`.
- Actions: Zigbee set (device or group), BLE / IR commands, MQTT publish with templates, radio reset, restart, LEDs, night mode, MQTT reconnect, `wait`, variables, rule calls, log.
- Run modes `single`, `restart`, `queued`; per-rule rate limit (default 10 runs / 10 s -> off 60 s), global cap (default 20 actions/s), both runtime settings (`au_engine_tune`), chaining depth limit.
- Trace of the last run (matched trigger, first false condition) and a dry-run condition check (`au_engine_check`).
- Block groups can be switched off per build (`AU_BLK_*`); Zigbee blocks are left out when built with `XZG_NO_COORDINATOR=1`.
- Size limits per set (`AU_LIMITS_SMALL` for 4 MB / no PSRAM, `AU_LIMITS_BIG` with PSRAM); errors carry a JSON path.

Rule format, block list and limits: [SCHEMA.md](SCHEMA.md). Full example: [schema/example.json](schema/example.json).

## 🚀 Quick start

```yaml
# main/idf_component.yml
dependencies:
  xyzroe/xzg_automation_component:
    git: https://github.com/xyzroe/xzg_automation_component.git
    version: v0.3.0
```

```c
#include "xzg_automation.h"

static const au_port_t port = {.now_ms = my_ms, .log = my_log /* zb_get, mqtt_pub, ... as needed */};

const au_limits_t lim = AU_LIMITS_SMALL;
au_err_t err;
au_set_t *set = au_compile(json, len, &lim, AU_BLK_ALL, &err);   // NULL: err.code / err.path / err.msg
au_engine_init(&port);
au_engine_swap(set);                                            // engine owns the set
// from one task: au_engine_event(&ev) for every input, au_engine_tick(now_ms) at least once per second
```

A runnable version: [examples/basic](examples/basic).

## 🏗️ Architecture

<p align="center"><img src="https://raw.githubusercontent.com/xyzroe/xzg_automation_component/main/docs/diagrams/architecture.svg" alt="Architecture: application event, trigger, conditions, do or else actions, platform function table" width="480"></p>

## 🔌 Integration API

- `include/xzg_automation.h`: compile / free, introspection (`au_subs`, `au_devs`, `au_mqtt_filters`), engine control
  (`au_engine_init/swap/event/tick/run/enable`), status JSON with trace, `au_engine_check`, `au_button_presses`, helpers (`au_topic_match`, `au_json_field`, `au_hash`).
- `include/automation_port.h`: `au_port_t`. Every callback is called from the engine task only and must only queue work. `NULL`
  members are allowed: the block then fails with `err:unsupported` (actions) or is false (conditions).
- The engine is not thread-safe: call it from one task. Persistence, REST, MQTT subscriptions, crash / safe-mode handling and the
  loop-guard echo cache belong to the application (in XZG: `main/automation_glue.c`, `main/automation_api.c`).

## 🧪 Tests

```sh
sh host_test/run.sh              # ASan + UBSan; cJSON from CJSON_DIR, IDF_PATH or a shallow clone
FUZZ_SECS=60 sh host_test/run.sh
```

CI runs the host tests and builds `examples/basic` for ESP32 and ESP32-S3.

## 🤝 Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md). Changes are listed in [CHANGELOG.md](CHANGELOG.md); security issues: [SECURITY.md](SECURITY.md).

## 📄 License

GPL-3.0, see [LICENSE](LICENSE).

## 💖 Support

If you find this project useful and want to support further development, you can sponsor or donate to the author:

<p align="center">
  <a href="https://github.com/sponsors/xyzroe" title="GitHub Sponsors"><img alt="GitHub Sponsors" src="https://img.shields.io/github/sponsors/xyzroe" style="margin:6px;"/></a>
  <a href="https://www.buymeacoffee.com/xyzroe" title="Buy Me a Coffee"><img alt="Buy Me a Coffee" src="https://img.shields.io/badge/Buy%20me%20a%20coffee-%23FFDD00.svg?logo=buy-me-a-coffee&logoColor=black" style="margin:6px;"/></a>
  <a href="https://www.paypal.com/paypalme/xyzroe" title="PayPal Me"><img alt="PayPal" src="https://img.shields.io/badge/PayPal-Donate-blue.svg?logo=paypal" style="margin:6px;"/></a>
  <a href="https://nowpayments.io/donation/xyzroe" title="Crypto donation via NOWPayments"><img alt="NOWPayments" src="https://img.shields.io/badge/Crypto-NOWPayments-purple.svg?logo=bitcoin" style="margin:6px;"/></a>
</p>

## 🤖 Made with AI

This component was designed, written and tested with AI agents running on [OpenClaw](https://github.com/openclaw/openclaw).
Models: Claude Opus 5.6 and Claude Sonnet 5.6 (Anthropic). Maintained by [xyzroe](https://github.com/xyzroe); provided as is, use at your own risk.
