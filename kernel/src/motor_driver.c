#include <encoder.h>
#include <gpio.h>
#include <motor_driver.h>
#include <pwm.h>
#include <stdint.h>
#include <unistd.h>

#define PWM_PERIOD 4000

#define MAX_DUTY_CYCLE 100

#define NUM_MOTORS UINT32_C(2)

#define GPIO_MOTOR_IN_ATTR \
    MODE_GP_OUTPUT, OUTPUT_PUSH_PULL, OUTPUT_SPEED_HIGH, PUPD_NONE, ALT0

static struct motor_attr motors[NUM_MOTORS];

// called by kernel_main once for each motor
void motor_init(enum motor_mapping motor, struct motor_attr *attr,
                struct encoder_pin_attr *enc_attr)
{
    // saves pins so that sys_motor_set can find them
    motors[motor] = *attr;

    // turn IN1 and IN2 into normal outputs
    gpio_init(attr->motor_in1.port, attr->motor_in1.num, GPIO_MOTOR_IN_ATTR);
    gpio_init(attr->motor_in2.port, attr->motor_in2.num, GPIO_MOTOR_IN_ATTR);
    gpio_init(attr->motor_en.port, attr->motor_en.num, MODE_ALT,
              OUTPUT_PUSH_PULL, OUTPUT_SPEED_VERY_HIGH, PUPD_PULL_DOWN,
              attr->timer.gpio_alt);

    // set up wheel encoder pins and interrupts
    encoder_init((enum encoder_mapping)motor, enc_attr);

    IS_COMP = (attr->timer.is_comp) ? 1 : 0;
    // start pwm at 0 duty so that motor is off at boot
    timer_start_pwm(PWM_PERIOD, 0, attr->timer.timer, attr->timer.channel);
}

// sets direction and speed (dury cycle) of h bridge
// duty cycle is percentage the motor is on (0, 100)
int sys_motor_set(enum motor_mapping motor, uint32_t duty_cycle,
                  direction_t direction)
{
    // check params
    if (motor >= NUM_MOTORS || duty_cycle > MAX_DUTY_CYCLE) return -1;

    struct motor_attr *m = &motors[motor];

    switch (direction) {
    // setting one motor high, one motor low will move the motor
    // forward or backward
    case FREE: // 0
        // leaves h bridge pins floating with duty cycle 0
        gpio_clr(m->motor_in1.port, m->motor_in1.num);
        gpio_clr(m->motor_in2.port, m->motor_in2.num);
        duty_cycle = 0;
        break;
    case FORWARD: // 1
        gpio_clr(m->motor_in2.port, m->motor_in2.num);
        gpio_set(m->motor_in1.port, m->motor_in1.num);
        break;
    case BACKWARD: // 2
        gpio_clr(m->motor_in1.port, m->motor_in1.num);
        gpio_set(m->motor_in2.port, m->motor_in2.num);
        break;
    case STOP: // 3
        // stops the motor
        gpio_set(m->motor_in1.port, m->motor_in1.num);
        gpio_set(m->motor_in2.port, m->motor_in2.num);
        duty_cycle = MAX_DUTY_CYCLE;
        break;
    default:
        return -1;
    }

    // set the power... converts the percent into timer ticks
    timer_set_duty_cycle(m->timer.timer, m->timer.channel,
                         PWM_PERIOD * duty_cycle / MAX_DUTY_CYCLE);
    return 0;
}
