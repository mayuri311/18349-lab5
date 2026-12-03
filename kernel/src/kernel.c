/**
 * @file kernel.c
 *
 * @brief      Kernel entry point
 *
 * @date
 * @author
 */

#include <arm.h>
#include <button.h>
#include <kernel.h>

#include <printk.h>
#include <systick.h>
#include <uart.h>

#include <i2c.h>
#include <lcd_driver.h>

#include <motor_driver.h>
#include <timer.h>

#define BAUD_RATE 115200

#define PRINT_PERIOD_MS 1000

#define EXTI0_IRQ   6
#define EXTI1_IRQ   7
#define EXTI9_5_IRQ 23

static struct motor_attr left_motor = {
    .motor_in1 = {GPIO_B, 10, 0},
    .motor_in2 = {GPIO_A, 8, 0},
    .motor_en = {GPIO_B, 3, 0},
    .timer = {.timer = 2, .channel = 2, .gpio_alt = ALT1, .is_comp = false},
};
static struct encoder_pin_attr left_encoder = {
    .encoder_pin_a = {GPIO_B, 6, EXTI9_5_IRQ},
    .encoder_pin_b = {GPIO_B, 0, EXTI0_IRQ},
};

static struct motor_attr right_motor = {
    .motor_in1 = {GPIO_A, 9, 0},
    .motor_in2 = {GPIO_C, 7, 0},
    .motor_en = {GPIO_B, 4, 0},
    .timer = {.timer = 3, .channel = 1, .gpio_alt = ALT2, .is_comp = false},
};
static struct encoder_pin_attr right_encoder = {
    .encoder_pin_a = {GPIO_A, 7, EXTI9_5_IRQ},
    .encoder_pin_b = {GPIO_C, 1, EXTI1_IRQ},
};

int kernel_main( void ) {
  init_349(); // DO NOT REMOVE THIS LINE

 
  uart_init( BAUD_RATE );
  systick_init();
 
  /*
  while ( 1 ) {
    printk( "Interrupt!\n" );
    systick_delay( PRINT_PERIOD_MS );
  }
    */

  // lcd is on i2c so i2c has to go first
  i2c_master_init( 100 );
  lcd_driver_init();
  lcd_clear();

  // servo pins + 20us timer for the pwm
  // servo_init();
  // timer_init( 2, 16, 20 );

  motor_init( LEFT_MOTOR, &left_motor, &left_encoder );
  motor_init( RIGHT_MOTOR, &right_motor, &right_encoder );
  button_init();

  // never comes back
  enter_user_mode();

  return 0;
}