cmake_minimum_required(VERSION 3.25.3)

project(
    Bootloader
    VERSION 0.1.0
    DESCRIPTION "Bootloader"
    LANGUAGES C ASM # asm for startup file
)

set(PLATFORM_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../platform")
set(STM_DIR "${PLATFORM_DIR}/stm")

# compile flags, build_firmware(), .bin/.hex, flash (to 0x08000000) and dump targets
include(${PLATFORM_DIR}/cmake/platform.cmake)
include(${PLATFORM_DIR}/cmake/post_build.cmake)
include(${PLATFORM_DIR}/cmake/custom_commands.cmake)

set(LINKER_SCRIPT "${STM_DIR}/stm32g473/STM32G473XXx_BOOTLOADER.ld")

file(GLOB HAL_SOURCES CONFIGURE_DEPENDS "${STM_DIR}/STM32G4xx_HAL_Driver/Src/*.c")
list(FILTER HAL_SOURCES EXCLUDE REGEX "_template\\.c$")

add_executable(Bootloader
    Src/bootloader.c
    ${STM_DIR}/stm32g473/startup_stm32g473xx.s
    ${STM_DIR}/system_stm32g4xx.c
    ${STM_DIR}/stm32g4xx_hal_timebase_tim.c # HAL tick on TIM6
    ${HAL_SOURCES}
)
target_include_directories(Bootloader PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Inc
    ${STM_DIR}/CMSIS/Device/ST/STM32G4xx/Include
    ${STM_DIR}/CMSIS/Include
    ${STM_DIR}/STM32G4xx_HAL_Driver/Inc
    ${PLATFORM_DIR}/common/Inc # stm32g4xx_hal_conf.h
)
target_compile_definitions(Bootloader PRIVATE USE_HAL_DRIVER STM32G4xx STM32G473xx)

build_firmware(Bootloader)
# linker scripts INCLUDE flash_layout.ld and the shared sections
target_link_options(Bootloader PRIVATE -L${STM_DIR}/stm32g473)
post_build(Bootloader)

add_flash_target(Bootloader)
add_dump_symbols_target(Bootloader)
add_dump_size_target(Bootloader)
add_erase_target()
