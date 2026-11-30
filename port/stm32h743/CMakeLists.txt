# Chip support: headers, CPU port and linker script (STM32H743xI).
# RTOS_STM32H743_PACKAGE: the package of the board's chip (gpio::Package, pin_functions.hpp):
# LQFP100 (STM32H743VIT6, FCU revision 3) or LQFP144 (STM32H743ZIT6, NUCLEO-H743ZI).
set(RTOS_STM32H743_PACKAGE "LQFP100" CACHE STRING "STM32H743 package (LQFP100: STM32H743VIT6, LQFP144: STM32H743ZIT6)")
set(rtos_h743_packages LQFP100 LQFP144)
set_property(CACHE RTOS_STM32H743_PACKAGE PROPERTY STRINGS ${rtos_h743_packages})
if(NOT RTOS_STM32H743_PACKAGE IN_LIST rtos_h743_packages)
    message(FATAL_ERROR "RTOS_STM32H743_PACKAGE must be one of ${rtos_h743_packages} (is ${RTOS_STM32H743_PACKAGE})")
endif()
add_library(rtos_stm32h743 INTERFACE)
target_include_directories(rtos_stm32h743 INTERFACE include)
target_link_libraries(rtos_stm32h743 INTERFACE rtos_port_cm7 rtos_stm32)
target_compile_definitions(rtos_stm32h743 INTERFACE RTOS_STM32H743_PACKAGE=${RTOS_STM32H743_PACKAGE})
target_link_options(rtos_stm32h743 INTERFACE -T${CMAKE_CURRENT_SOURCE_DIR}/stm32h743xi.ld)
set_property(TARGET rtos_stm32h743 APPEND PROPERTY INTERFACE_LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/stm32h743xi.ld)

# Vector table. Added to every firmware image as objects (rtos_add_firmware).
# early_init.cpp: the start-up's chip hook (D2 SRAM clocks before .dma_buffer is zeroed).
add_library(rtos_stm32h743_vectors OBJECT src/vectors.cpp src/early_init.cpp)
target_link_libraries(rtos_stm32h743_vectors PRIVATE rtos_stm32h743)
set(RTOS_CHIP_VECTORS rtos_stm32h743_vectors CACHE INTERNAL "vector table of the chip of this build")
