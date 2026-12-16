#include "i2c.h"
#include <util/delay.h>

// Wait for TWINT, give up after ~4 ms. 0 = ok
static uint8_t i2c_wait(void) {
  for (uint8_t t = 4; !(TWCR & (1 << TWINT)); t--) {
    if (t == 0) return 1;
    _delay_ms(1);
  }
  return 0;
}

void init_i2c(uint32_t speed) {
  PORTC |= (1 << PC4) | (1 << PC5);  // pull-up SDA/SCL
  TWSR = 0;                          // prescaler 1
  TWBR = ((F_CPU / speed) - 16) / 2;
}

// START + address byte. 0 = ok, 1 = start fail / timeout / NACK
uint8_t i2c_start(uint8_t addr_rw) {
  TWCR = (1 << TWINT) | (1 << TWSTA) | (1 << TWEN);
  if (i2c_wait() || TW_STATUS != TW_START) return 1;

  TWDR = addr_rw;
  TWCR = (1 << TWINT) | (1 << TWEN);
  if (i2c_wait()) return 1;

  uint8_t ack = (addr_rw & 1) ? TW_MR_SLA_ACK : TW_MT_SLA_ACK;
  return TW_STATUS != ack;
}

void i2c_stop(void) {
  TWCR = (1 << TWINT) | (1 << TWEN) | (1 << TWSTO);
}

void i2c_write(uint8_t data) {
  TWDR = data;
  TWCR = (1 << TWINT) | (1 << TWEN);
  i2c_wait();
}

void i2c_read(uint8_t *data, uint8_t ack) {
  TWCR = (1 << TWINT) | (1 << TWEN) | (ack ? (1 << TWEA) : 0);
  i2c_wait();
  *data = TWDR;
}
