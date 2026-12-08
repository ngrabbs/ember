#pragma once
#ifdef IHU_STM32
#include "stm32_board.h"
#else
#include "hardware/i2c.h"
#endif
#include "eps_diagnostics.h"
#include "../shared/ltc4162_registers.h"

/* Observational reader, matching the existing IHU's SMBus/PEC protocol.
 * Explicit ADC override changes only force_telemetry_on, never charge policy.
 * Feather SDA/GPIO2 and SCL/GPIO3 use I2C1. */
static inline void eps_bus_init(void) {
#ifdef IHU_STM32
    ihu_i2c_init();
#else
    i2c_init(i2c1,100000);
    gpio_set_function(2,GPIO_FUNC_I2C);gpio_set_function(3,GPIO_FUNC_I2C);
    gpio_pull_up(2);gpio_pull_up(3);
#endif
}
static uint8_t eps_pec(uint8_t crc,uint8_t byte) {
    crc^=byte;
    for(unsigned bit=0;bit<8;++bit)crc=(uint8_t)((crc<<1)^((crc&0x80)?7:0));
    return crc;
}
static enum eps_error eps_word(uint8_t reg,uint16_t *out) {
    const uint8_t addr=0x68;uint8_t data[3];
#ifdef IHU_STM32
    enum eps_error error=ihu_i2c_read_register(addr,reg,data,sizeof(data));
    if(error!=EPS_OK)return error;
#else
    int written=i2c_write_timeout_us(i2c1,addr,&reg,1,true,10000);
    if(written!=1)return written==PICO_ERROR_TIMEOUT?EPS_TIMEOUT:EPS_I2C_ERROR;
    int read=i2c_read_timeout_us(i2c1,addr,data,3,false,10000);
    if(read!=3)return read==PICO_ERROR_TIMEOUT?EPS_TIMEOUT:EPS_I2C_ERROR;
#endif
    uint8_t crc=eps_pec(0,addr<<1);crc=eps_pec(crc,reg);
    crc=eps_pec(crc,(addr<<1)|1);crc=eps_pec(crc,data[0]);crc=eps_pec(crc,data[1]);
    if(crc!=data[2])return EPS_CHECKSUM;
    *out=(uint16_t)(data[0]|(uint16_t)data[1]<<8);return EPS_OK;
}
static enum eps_error eps_read(ltc4162_raw_t *out,uint8_t *failed_register) {
    ltc4162_raw_t next;
#define READ(name,address) {enum eps_error error=eps_word(address,&next.name); \
    if(error!=EPS_OK) {*failed_register=address;return error;}}
    LTC4162_READOUT_REGISTERS(READ)
#undef READ
    *out=next;return EPS_OK;
}
enum { EPS_FORCE_ADC_BIT = 1u << 2 };
static inline bool eps_adc_forced(uint16_t config){
    return (config & EPS_FORCE_ADC_BIT)!=0;
}
static bool eps_force_adc(bool enable,uint16_t *before,uint16_t *after) {
    if(eps_word(LTC4162_REG_config_bits,before)!=EPS_OK)return false;
    uint16_t wanted=enable?(*before|EPS_FORCE_ADC_BIT):(*before&~EPS_FORCE_ADC_BIT);
    if(wanted!=*before) {
        uint8_t data[3]={LTC4162_REG_config_bits,(uint8_t)wanted,(uint8_t)(wanted>>8)};
#ifdef IHU_STM32
        if(!ihu_i2c_write(0x68,data,sizeof(data)))return false;
#else
        if(i2c_write_timeout_us(i2c1,0x68,data,3,false,10000)!=3)return false;
#endif
    }
    return eps_word(LTC4162_REG_config_bits,after)==EPS_OK && *after==wanted;
}
