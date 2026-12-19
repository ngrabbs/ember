#pragma once
static bool clock_read(uint8_t reg, uint8_t *value) {
    return i2c_write_timeout_us(i2c0, 0x60, &reg, 1, true, 2000) == 1 &&
           i2c_read_timeout_us(i2c0, 0x60, value, 1, false, 2000) == 1;
}
static bool clock_write(uint8_t reg, uint8_t value, bool verify) {
    uint8_t tx[] = {reg, value}, actual;
    if (i2c_write_timeout_us(i2c0, 0x60, tx, 2, false, 2000) != 2) return false;
    return !verify || (clock_read(reg, &actual) && actual == value);
}
static bool clock_modify(uint8_t reg, uint8_t mask, uint8_t value) {
    uint8_t old;
    return clock_read(reg, &old) && clock_write(reg, (old & ~mask) | (value & mask), true);
}
