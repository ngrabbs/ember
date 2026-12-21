cmake_minimum_required(VERSION 3.13)
project(lc3103_probe C ASM)
set(CMAKE_C_STANDARD 11)

# A separate project prevents loading an IHU startup profile onto the fixture.
if(DEFINED IHU_TARGET OR IHU_UHF_STARTUP OR IHU_BOOT_RX_ONLY OR IHU_BOOT_DEMO OR
   IHU_FLIGHT_CONFIGURATION OR IHU_D07_LIVE_STOP OR D08_POWER_SIM OR TRANSCEIVER_UHF_STARTUP)
    message(FATAL_ERROR "BQ-02 source excludes IHU, flight, power and RF profiles")
endif()
string(LENGTH "${LC3103_UID}" uid_length)
if(NOT uid_length EQUAL 24 OR NOT "${LC3103_UID}" MATCHES "^[a-fA-F0-9]+$" OR
   "${LC3103_UID}" MATCHES "^(0+|[fF]+)$")
    message(FATAL_ERROR "Specify -DLC3103_UID=<24 hex digits in STM A UART order>")
endif()
if(NOT "${BQ02_REVISION}" MATCHES "^[1-9][0-9]*$" OR BQ02_REVISION GREATER 1048574)
    message(FATAL_ERROR "Specify -DBQ02_REVISION=<Feather assignment revision, 1..1048574>")
endif()
string(LENGTH "${EMBER_GIT_REVISION}" sha_length)
if(NOT sha_length EQUAL 40 OR NOT "${EMBER_GIT_REVISION}" MATCHES "^[0-9a-f]+$" OR
   NOT "${EMBER_GIT_DIRTY}" MATCHES "^[01]$")
    message(FATAL_ERROR "Supply full source identity using source_identity.py")
endif()
foreach(i RANGE 0 2)
    math(EXPR offset "8 * ${i}")
    string(SUBSTRING "${LC3103_UID}" ${offset} 8 UID${i})
endforeach()
configure_file(config.h.in config.h @ONLY)

include(FetchContent)
set(board "${CMAKE_CURRENT_SOURCE_DIR}/../stm32")
include("${board}/dependencies.cmake")
set(image lc3103-probe)
add_executable(${image} main.c probe.c boot.c
    "${ihu_hal_g0_SOURCE_DIR}/Src/stm32g0xx_hal_flash.c"
    "${ihu_hal_g0_SOURCE_DIR}/Src/stm32g0xx_hal_fdcan.c"
    "${ihu_cmsis_g0_SOURCE_DIR}/Source/Templates/system_stm32g0xx.c"
    "${ihu_cmsis_g0_SOURCE_DIR}/Source/Templates/gcc/startup_stm32g0b1xx.s")
set_target_properties(${image} PROPERTIES SUFFIX .elf)
target_include_directories(${image} PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}" "${board}" ../../comms_transport
    "${ihu_hal_g0_SOURCE_DIR}/Inc" "${ihu_cmsis_g0_SOURCE_DIR}/Include"
    "${ihu_cmsis_core_SOURCE_DIR}/CMSIS/Core/Include")
target_compile_definitions(${image} PRIVATE STM32G0B1xx LC3103_PROBE BQ02_REVISION=${BQ02_REVISION}u)
set(cpu -mcpu=cortex-m0plus -mthumb -mfloat-abi=soft)
target_compile_options(${image} PRIVATE ${cpu} -Os -Wall -Wextra -Werror -g3
    -ffunction-sections -fdata-sections)
target_link_options(${image} PRIVATE ${cpu} -nostartfiles --specs=nano.specs --specs=nosys.specs
    "-T${board}/stm32g0b1.ld" "-T${CMAKE_CURRENT_SOURCE_DIR}/probe.ld" -Wl,--gc-sections "-Wl,-Map=${image}.elf.map")
set_property(TARGET ${image} APPEND PROPERTY LINK_DEPENDS "${board}/stm32g0b1.ld" "${CMAKE_CURRENT_SOURCE_DIR}/probe.ld")
add_custom_command(TARGET ${image} POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${image}> ${image}.bin
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${image}>)
