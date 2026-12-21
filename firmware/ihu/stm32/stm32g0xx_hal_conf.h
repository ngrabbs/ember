#ifndef LC3103_HAL_CONF_H
#define LC3103_HAL_CONF_H
#define HAL_MODULE_ENABLED
#define HAL_FDCAN_MODULE_ENABLED
#define USE_HAL_FDCAN_REGISTER_CALLBACKS 0U
#define USE_RTOS 0U
#define assert_param(expr) ((void)0U)
#include "stm32g0xx_hal_fdcan.h"
#if defined(IHU_ENGINEERING_A) || defined(LC3103_PROBE)
#define HAL_FLASH_MODULE_ENABLED
#include "stm32g0xx_hal_flash.h"
#else
#define HAL_I2C_MODULE_ENABLED
#define USE_HAL_I2C_REGISTER_CALLBACKS 0U
#include "stm32g0xx_hal_dma.h"
#include "stm32g0xx_hal_i2c.h"
#endif
#endif
