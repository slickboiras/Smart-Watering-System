#include <avr/io.h>
#include <util/delay.h>
#include "i2c.h"

#define BH1750_ADDR       (0x23)

// Higher raw = drier. ON above OFF gives hysteresis
#define SOIL_RAW_PUMP_ON  (222)    // dry: start watering above this (~40%)
#define SOIL_RAW_PUMP_OFF (206)    // wet: stop watering below this (~70%)
#define LUX_MAX           (15000)  // only water when lux < 15000 (overcast, not harsh sun), GM1030C scale

// Pump (IRLZ44N gate) on PB0 (pin 14, D8), HIGH = ON
#define PUMP_PIN          (PB0)

// One-time-H measurement. 0 = ok, 1 = I2C error
static uint8_t bh1750_read(uint16_t *raw) {
  if (i2c_start((BH1750_ADDR << 1) | TW_WRITE)) { i2c_stop(); return 1; }
  i2c_write(0x20);
  i2c_stop();
  _delay_ms(120);

  if (i2c_start((BH1750_ADDR << 1) | TW_READ)) { i2c_stop(); return 1; }
  uint8_t hi, lo;
  i2c_read(&hi, 1);
  i2c_read(&lo, 0);
  i2c_stop();
  *raw = ((uint16_t)hi << 8) | lo;
  return 0;
}

static uint16_t soil_read(void) {
  ADCSRA |= (1 << ADSC);
  while (ADCSRA & (1 << ADSC)) {}
  return ADC;
}

int main(void) {
  init_i2c(400000);

  // BH1750 power on
  if (!i2c_start((BH1750_ADDR << 1) | TW_WRITE)) i2c_write(0x01);
  i2c_stop();
  _delay_ms(150);

  // ADC on A0, AVcc ref, prescaler 128
  DIDR0  = (1 << ADC0D);
  ADMUX  = (1 << REFS0);
  ADCSRA = (1 << ADEN) | (1 << ADPS2) | (1 << ADPS1) | (1 << ADPS0);
  soil_read();  // first conversion is discarded

  DDRB |= (1 << PUMP_PIN);  // pump starts OFF
  uint8_t pump_on = 0;

  while (1) {
    uint16_t raw;
    // Water only if the light reading worked and it is not scorching
    // lux = raw / 1.2 * 1.5  (datasheet formula, times 1.5 to match GM1030C)
    uint8_t light_ok = !bh1750_read(&raw) && (uint32_t)raw * 10 / 12 * 15 / 10 < LUX_MAX;
    uint16_t soil_raw = soil_read();

    if (!pump_on && soil_raw > SOIL_RAW_PUMP_ON && light_ok) pump_on = 1;
    else if (pump_on && (soil_raw < SOIL_RAW_PUMP_OFF || !light_ok)) pump_on = 0;

    if (pump_on) PORTB |=  (1 << PUMP_PIN);
    else         PORTB &= ~(1 << PUMP_PIN);

    _delay_ms(100);
  }
}
