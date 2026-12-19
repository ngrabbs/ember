# Match the CMSIS/HAL revisions used in the tested LC3103 build.
FetchContent_Declare(ihu_cmsis_core
    GIT_REPOSITORY https://github.com/ARM-software/CMSIS_5.git
    GIT_TAG 2b7495b8535bdcb306dac29b9ded4cfb679d7e5c)
FetchContent_Declare(ihu_cmsis_g0
    GIT_REPOSITORY https://github.com/STMicroelectronics/cmsis-device-g0.git
    GIT_TAG 7c77b7cbcee497dfbb5cc08f9562a80515e78013)
FetchContent_Declare(ihu_hal_g0
    GIT_REPOSITORY https://github.com/STMicroelectronics/stm32g0xx-hal-driver.git
    GIT_TAG 289ef6c8ff0922878e99d253f29be76851f8f28e)
foreach(dependency IN ITEMS ihu_cmsis_core ihu_cmsis_g0 ihu_hal_g0)
    FetchContent_GetProperties(${dependency})
    if(NOT ${dependency}_POPULATED)
        FetchContent_Populate(${dependency})
    endif()
endforeach()

set(board "${CMAKE_CURRENT_LIST_DIR}")
set(port "${ember_freertos_SOURCE_DIR}/portable/GCC/ARM_CM0")
set(linker_script "${board}/stm32g0b1.ld")
add_executable(ihu-lc3103
    "${board}/stm32_board.c" "${board}/fdcan.c"
    main.c runtime.c app.c ../shared/ember_protocol/protocol.c
    "${ihu_hal_g0_SOURCE_DIR}/Src/stm32g0xx_hal_fdcan.c"
    "${ihu_hal_g0_SOURCE_DIR}/Src/stm32g0xx_hal_i2c.c"
    "${ihu_cmsis_g0_SOURCE_DIR}/Source/Templates/system_stm32g0xx.c"
    "${ihu_cmsis_g0_SOURCE_DIR}/Source/Templates/gcc/startup_stm32g0b1xx.s"
    "${ember_freertos_SOURCE_DIR}/tasks.c"
    "${ember_freertos_SOURCE_DIR}/queue.c"
    "${ember_freertos_SOURCE_DIR}/list.c"
    "${ember_freertos_SOURCE_DIR}/timers.c"
    "${port}/port.c" "${port}/portasm.c")
set_target_properties(ihu-lc3103 PROPERTIES SUFFIX .elf)
target_include_directories(ihu-lc3103 PRIVATE
    . ../comms_transport "${board}"
    "${CMAKE_CURRENT_BINARY_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/generated"
    "${ihu_hal_g0_SOURCE_DIR}/Inc" "${ihu_cmsis_g0_SOURCE_DIR}/Include"
    "${ihu_cmsis_core_SOURCE_DIR}/CMSIS/Core/Include"
    "${ember_freertos_SOURCE_DIR}/include" "${port}")
target_compile_definitions(ihu-lc3103 PRIVATE STM32G0B1xx IHU_STM32 ${ihu_profile_definitions})
set(cpu -mcpu=cortex-m0plus -mthumb -mfloat-abi=soft)
target_compile_options(ihu-lc3103 PRIVATE ${cpu} -Wall -Wextra -Werror
    -ffunction-sections -fdata-sections -g3 -Os)
target_link_options(ihu-lc3103 PRIVATE ${cpu} -nostartfiles --specs=nano.specs --specs=nosys.specs
    -Wl,-u,_printf_float "-T${linker_script}" -Wl,--gc-sections
    "-Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/ihu-lc3103.elf.map" -Wl,--print-memory-usage)
set_property(TARGET ihu-lc3103 APPEND PROPERTY LINK_DEPENDS "${linker_script}")
add_custom_command(TARGET ihu-lc3103 POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:ihu-lc3103> ihu-lc3103.bin
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:ihu-lc3103>)
