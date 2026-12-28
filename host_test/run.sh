#!/bin/sh
# Host tests (ASan + UBSan). cJSON: CJSON_DIR, else IDF_PATH, else a shallow clone of cJSON v1.7.19 into /tmp.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
if [ -z "$CJSON_DIR" ]; then
  if [ -n "$IDF_PATH" ] && [ -f "$IDF_PATH/components/json/cJSON/cJSON.c" ]; then CJSON_DIR=$IDF_PATH/components/json/cJSON
  else
    CJSON_DIR=/tmp/xzg_automation_cjson
    [ -f "$CJSON_DIR/cJSON.c" ] || git clone -q --depth 1 -b v1.7.19 https://github.com/DaveGamble/cJSON.git "$CJSON_DIR"
  fi
fi
exec make -C "$HERE" test CJSON_DIR="$CJSON_DIR" ${FUZZ_SECS:+FUZZ_SECS=$FUZZ_SECS}
