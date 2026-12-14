#ifndef I2C_H
#define I2C_H

#include <avr/io.h>
#include <util/twi.h>

void    init_i2c(uint32_t speed);
uint8_t i2c_start(uint8_t addr_rw);  // 0 = ok
void    i2c_stop(void);
uint8_t i2c_write(uint8_t data);     // 0 = ACK
uint8_t i2c_read(uint8_t *data, uint8_t ack);

#endif
