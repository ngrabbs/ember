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
