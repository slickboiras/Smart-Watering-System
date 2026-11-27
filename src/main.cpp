#include <avr/io.h>
#include <util/delay.h>  // for _delay_ms()
#include "i2c.h"
#define BH1750_ADDRESS  (0x23)

#define USART_BAUDRATE 9600 // Desired Baud Rate
#define BAUD_PRESCALER (((F_CPU / (USART_BAUDRATE * 16UL))) - 1)

#define ASYNCHRONOUS (0<<UMSEL00) // USART Mode Selection

#define DISABLED    (0<<UPM00)
#define EVEN_PARITY (2<<UPM00)
#define ODD_PARITY  (3<<UPM00)
#define PARITY_MODE  DISABLED // USART Parity Bit Selection

#define ONE_BIT (0<<USBS0)
#define TWO_BIT (1<<USBS0)
#define STOP_BIT ONE_BIT      // USART Stop Bit Selection

#define FIVE_BIT  (0<<UCSZ00)
#define SIX_BIT   (1<<UCSZ00)
#define SEVEN_BIT (2<<UCSZ00)
#define EIGHT_BIT (3<<UCSZ00)
#define DATA_BIT   EIGHT_BIT  // USART Data Bit Selection

void USART_TransmitPolling(uint8_t DataByte)
{
  while (( UCSR0A & (1<<UDRE0)) == 0) {}; // Do nothing until UDR is ready
  UDR0 = DataByte;
}

void USART_Print(const char str[])
{
  // Send the string character by character until the null terminator
  for (uint8_t i = 0; str[i] != '\0'; i++) {
    USART_TransmitPolling(str[i]);
  }
}

void USART_PrintNumber(uint16_t num)
{
  // Convert the number to ASCII digits (stored in reverse order)
  char digits[5];
  uint8_t i = 0;
  do {
    digits[i++] = '0' + (num % 10);
    num /= 10;
  } while (num > 0);
  // Send the digits from the most significant one
  while (i > 0) {
    USART_TransmitPolling(digits[--i]);
  }
}

// Higher raw = drier. ON threshold must be above OFF threshold (hysteresis)
#define SOIL_RAW_PUMP_ON  (300)   // dry: start watering above this
#define SOIL_RAW_PUMP_OFF (200)   // wet: stop watering below this

// Pump (IRLZ44N gate) on PB0 (pin 14, D8), HIGH = pump ON
#define PUMP_PIN          (PB0)
#define LUX_MAX           (20000) // only water when lux < 20000 (not scorching)

uint8_t init_bh1750() {
  uint8_t result;
  // Start I2C transmission for write
  result = i2c_start_transmission( (BH1750_ADDRESS << 1) | TW_WRITE);
  if ( result ) {
    i2c_end_transmission();
    USART_Print("I2C Failed to init\n");
    return 1; // error
  }

  i2c_write( 0x01 ); // Send POWER_ON command
  // End I2C transmission
  i2c_end_transmission();
  _delay_ms(150);
  USART_Print("Init Succes\n");
  return 0;
}

uint8_t bh1750_read( uint16_t *raw_value ) {
  uint8_t result;
  // Start I2C transmission for write
  result = i2c_start_transmission( (BH1750_ADDRESS << 1) | TW_WRITE);
  if ( result ) {
    i2c_end_transmission();
    USART_Print("BH1750: I2C operation failed...!\n");
    return 1; // error
  }
  // Send command to initiate single measurement with 1.0x resolution
  i2c_write( 0x20 );
  // End I2C transmission
  i2c_end_transmission();
  _delay_ms(120);

  // Start I2C transmission for read
  result = i2c_start_transmission( (BH1750_ADDRESS << 1) | TW_READ );
  if ( result ) {
    USART_Print("BH1750: I2C operation failed...!\n");
    i2c_end_transmission();
    return 2; // error
  }
  // Read two bytes of light data
  uint8_t buf[2] = {0x00,0x00};
  i2c_read(&buf[0], 1 /*ACK*/);
  i2c_read(&buf[1], 0 /*NACK*/);
  // End I2C transmission
  i2c_end_transmission();
  *raw_value = (buf[0] << 8) | buf[1];
  return 0;
}


int main(void) {

  // Initialize I2C
  init_i2c(400000);

  // ===== USART Init (9600_8_N_1) =====
  // Set Baud Rate
  UBRR0H = BAUD_PRESCALER >> 8;
  UBRR0L = BAUD_PRESCALER;
  UCSR0A = 0x00;

  // Set Frame Format
  UCSR0C = ASYNCHRONOUS | PARITY_MODE | STOP_BIT | DATA_BIT;

  // Enable Receiver and Transmitter
  UCSR0B = (1<<RXEN0) | (1<<TXEN0);

  // Initialize BH1750
  init_bh1750();

  // ===== Init ADC (soil sensor di A0) =====
  DDRC  &= ~(1 << DDC0);                               // PC0/A0 input
  DIDR0 |= (1 << ADC0D);                               // matikan digital input buffer A0
  ADMUX  = (1 << REFS0);                               // Vref = AVcc, ADLAR=0, MUX=0000 (A0)
  ADCSRA = (1 << ADPS2) | (1 << ADPS1) | (1 << ADPS0); // prescaler 128 -> 125 kHz
  ADCSRA |= (1 << ADEN);                               // enable ADC
  ADCSRA |= (1 << ADSC);                               // konversi pertama (dummy)
  while (ADCSRA & (1 << ADSC));

  // ===== Init pump output (start OFF) =====
  DDRB  |=  (1 << PUMP_PIN);
  PORTB &= ~(1 << PUMP_PIN);
  uint8_t pump_on = 0;

  while (1) {
    uint16_t value;
    uint8_t result;
    uint16_t lux = 0;
    result = bh1750_read(&value);
    if (!result) {
      lux = (uint32_t)value * 10 / 12; // lux = raw / 1.2
      USART_Print("Lux:");
      USART_PrintNumber(lux);
      USART_Print(" ");
    } else {
      _delay_ms(100);
      USART_Print("Lux:---- (err=");
      USART_PrintNumber(result);
      USART_Print(") ");
    }
    // ===== Baca soil sensor: 1 sampel dari A0 =====
    ADMUX &= ~((1 << MUX3) | (1 << MUX2) | (1 << MUX1) | (1 << MUX0)); // pilih A0
    ADCSRA |= (1 << ADSC);                    // mulai konversi
    while (ADCSRA & (1 << ADSC));             // tunggu selesai
    uint16_t soil_raw = ADC;                  // hasil 10-bit (0-1023)

    // ===== Pump control: soil AND light =====
    // Light is OK only if BH1750 was read successfully and it is not scorching.
    // If the light sensor fails, do not water (we cannot tell if it is midday).
    uint8_t light_ok = (!result && lux < LUX_MAX);

    if (!pump_on && soil_raw > SOIL_RAW_PUMP_ON && light_ok) {
      pump_on = 1;                       // dry soil and not too bright -> water
    } else if (pump_on && (soil_raw < SOIL_RAW_PUMP_OFF || !light_ok)) {
      pump_on = 0;                       // wet enough, or sun got too strong -> stop
    }
    if (pump_on) PORTB |=  (1 << PUMP_PIN);
    else         PORTB &= ~(1 << PUMP_PIN);

    USART_Print("Soil raw:");
    USART_PrintNumber(soil_raw);
    USART_Print(" Pump:");
    USART_Print(pump_on ? "ON\n" : "OFF\n");
    _delay_ms(100);
  }
  return 0;
}
