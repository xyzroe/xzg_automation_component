# xzg_automation: trigger -> condition -> action rule engine (pure C99 + cJSON; host-testable, see host_test/).
# Public API: include/xzg_automation.h, platform vtable: include/automation_port.h, rule format: SCHEMA.md.
idf_component_register(
    SRCS src/automation_rule.c src/automation_eval.c src/automation_limits.c src/automation_time.c src/automation_sun.c
    INCLUDE_DIRS include
    PRIV_INCLUDE_DIRS src
    PRIV_REQUIRES espressif__cjson
)
# Zigbee blocks are compiled unless the build sets XZG_NO_COORDINATOR=1 in the environment (XZG: <variant>-minimal)
if(NOT "$ENV{XZG_NO_COORDINATOR}" STREQUAL "1")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE AU_ZB=1)
else()
    target_compile_definitions(${COMPONENT_LIB} PRIVATE AU_ZB=0)
endif()
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror=implicit-function-declaration -Wno-format-truncation)
