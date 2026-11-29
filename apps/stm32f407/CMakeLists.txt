# STM32F407 examples (RTOS_CHIP = stm32f407, preset arm-f407): the kernel self-test on the bare
# chip and the compile check of all its drivers. Boards come with the products.
rtos_add_firmware(f407_selftest SOURCES ../selftest/main.cpp ../selftest/stm32f407/target.cpp
                  LIBRARIES rtos_stm32f407)
target_include_directories(f407_selftest PRIVATE ../selftest ../selftest/stm32f407)

# compile check of all chip drivers (instantiated with a 168 MHz clock tree, not linked)
add_library(rtos_f407_drivers_check OBJECT drivers_check.cpp)
target_link_libraries(rtos_f407_drivers_check PRIVATE rtos_stm32f407)

# ---- self-test in the emulators (ctest --preset arm-f407) ------------------------
# Renode only: there is no QEMU machine for the F407 yet (CLAUDE.md lists the exception).
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(RTOS_RUNNER ${PROJECT_SOURCE_DIR}/emulation/run.py)
if(EXISTS "${RTOS_RENODE}")
    add_test(NAME f407_selftest_renode
             COMMAND Python3::Interpreter ${RTOS_RUNNER} renode $<TARGET_FILE:f407_selftest> --platform stm32f407
                     --exe ${RTOS_RENODE})
endif()
