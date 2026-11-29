# Chip support: headers, CPU port and linker script (STM32F407xE in the LQFP100: STM32F407VET6).
# The linker script is the xE's (512 KB flash, 128 KB SRAM); an xG board passes its own with
# RTOS_STM32F407_LINKER_SCRIPT.
set(RTOS_STM32F407_LINKER_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/stm32f407xe.ld" CACHE FILEPATH
    "linker script of the STM32F407 part")
add_library(rtos_stm32f407 INTERFACE)
target_include_directories(rtos_stm32f407 INTERFACE include)
target_link_libraries(rtos_stm32f407 INTERFACE rtos_port_cm4 rtos_stm32)
target_link_options(rtos_stm32f407 INTERFACE -T${RTOS_STM32F407_LINKER_SCRIPT})
set_property(TARGET rtos_stm32f407 APPEND PROPERTY INTERFACE_LINK_DEPENDS ${RTOS_STM32F407_LINKER_SCRIPT})

# Vector table. Added to every firmware image as objects (rtos_add_firmware).
add_library(rtos_stm32f407_vectors OBJECT src/vectors.cpp)
target_link_libraries(rtos_stm32f407_vectors PRIVATE rtos_stm32f407)
set(RTOS_CHIP_VECTORS rtos_stm32f407_vectors CACHE INTERNAL "vector table of the chip of this build")
