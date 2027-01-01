### ElconChargerInterface board build
## Config hardcoded for G473 series MCUS
cmake_minimum_required(VERSION 3.25.3)

## USER EDIT THESE LINES:

project(
    Elcon
    VERSION 1.0.0
    DESCRIPTION "ElconChargerInterface"
    LANGUAGES C ASM # asm for startup file
)

## END USER EDIT

include(${CMAKE_CURRENT_LIST_DIR}/../../platform/cmake/board_build.cmake)
