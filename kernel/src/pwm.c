#include <printk.h>
#include <pwm.h>
#include <rcc.h>
#include <unistd.h>

/** @brief TIM1 register map */
struct tim1 {
    volatile uint32_t cr1;     /**< 00 Control Register 1 */
    volatile uint32_t cr2;     /**< 04 Control Register 2 */
    volatile uint32_t smcr;    /**< 08 Slave Mode Control */
    volatile uint32_t dier;    /**<*< 0C DMA/Interrupt Enable */
    volatile uint32_t sr;      /**< 10 Status Register */
    volatile uint32_t egr;     /**< 14 Event Generation */
    volatile uint32_t ccmr[2]; /**< 18-1C Capture/Compare Mode */
    volatile uint32_t ccer;    /**< 20 Capture/Compare Enable */
    volatile uint32_t cnt;     /**< 24 Counter Register */
    volatile uint32_t psc;     /**< 28 Prescaler Register */
    volatile uint32_t arr;     /**< 2C Auto-Reload Register */
    volatile uint32_t rcr;     /**< 30 Repetition Counter Register */
    volatile uint32_t ccr[4];  /**< 34-40 Capture/Compare */
    volatile uint32_t bdtr;    /**< 44 Break and Dead-Time Register */
    volatile uint32_t dcr;     /**< 48 DMA Control Register */
    volatile uint32_t dmar;    /**< 4C DMA address for full transfer Register */
};

/** @brief TIM2-5 register map */
struct tim2_5 {
    volatile uint32_t cr1;        /**< 00 Control Register 1 */
    volatile uint32_t cr2;        /**< 04 Control Register 2 */
    volatile uint32_t smcr;       /**< 08 Slave Mode Control */
    volatile uint32_t dier;       /**< 0C DMA/Interrupt Enable */
    volatile uint32_t sr;         /**< 10 Status Register */
    volatile uint32_t egr;        /**< 14 Event Generation */
    volatile uint32_t ccmr[2];    /**< 18-1C Capture/Compare Mode */
    volatile uint32_t ccer;       /**< 20 Capture/Compare Enable */
    volatile uint32_t cnt;        /**< 24 Counter Register */
    volatile uint32_t psc;        /**< 28 Prescaler Register */
    volatile uint32_t arr;        /**< 2C Auto-Reload Register */
    volatile uint32_t reserved_1; /**< 30 */
    volatile uint32_t ccr[4];     /**< 34-40 Capture/Compare */
    volatile uint32_t reserved_2; /**< 44 */
    volatile uint32_t dcr;        /**< 48 DMA Control Register */
    volatile uint32_t dmar; /**< 4C DMA address for full transfer Register */
    volatile uint32_t or ;  /**< 50 Option Register */
};

uint8_t IS_COMP = 0;

#define TIM1_BASE ((struct tim1 *)0x40010000)

struct tim2_5 *const timer_base_pwm[] = {(void *)0x0,         // N/A
                                         (void *)0x0,         // N/A
                                         (void *)0x40000000,  // TIM2
                                         (void *)0x40000400,  // TIM3
                                         (void *)0x40000800,  // TIM4
                                         (void *)0x40000C00}; // TIM5

#define CR1_CEN      (1 << 0)   // counter on
#define CR1_ARPE     (1 << 7)   // buffer ARR
#define EGR_UG       (1 << 0)   // load buffered values
#define CCMR_PWM1    (0x6 << 4) // PWM mode 1
#define CCMR_PRELOAD (1 << 3)   // buffer CCR so changes land between periods
#define CCER_E       (1 << 0)   // normal output on
#define CCER_NE      (1 << 2)   // complementary output on
#define BDTR_MOE     (1 << 15)  // TIM1 main output enable

// TIM1 matches TIM2-5 for every register used here except BDTR
static struct tim2_5 *get_timer(uint32_t timer, uint32_t channel) {
    if (timer < 1 || timer > 5 || channel < 1 || channel > 4) return NULL;
    if (timer == 1) return (struct tim2_5 *)TIM1_BASE;
    return timer_base_pwm[timer];
}

// on startup per motor we call timer_start_pwm
// periodically the PID compares the measured RPM to the target and picks a duty
// which then calls motor_set -> SVC -> svc_motor_set
// svc_motor_set then sets the direction and duty cycle
// the pwm signal goes to H-bridge which controls motor's power supply
// the encoders then see the new speed and repeats

// prev timer fires interrupt at fixed rate and keep track of ticks passed
// timer_start_pwm involves hardware pwn that has parameters for timer period,
// frequencies as before but hardware takes care of turning on and off gpio pin
void timer_start_pwm(uint32_t period, uint32_t duty_cycle, uint32_t timer, uint32_t channel) {
    struct tim2_5 *tim = get_timer(timer, channel);
    if (tim == NULL || period == 0 || duty_cycle > period) return;

    // clock on (TIM1 is on APB2, TIM2-5 are on APB1)
    struct rcc_reg_map *rcc = RCC_BASE;
    if (timer == 1) rcc->apb2_enr |= (1 << 0);
    else            rcc->apb1_enr |= (1 << (timer - 2));

    // period and duty cycle, in 16 MHz ticks
    tim->psc = 0;
    tim->arr = period - 1;
    tim->ccr[channel - 1] = duty_cycle;

    // PWM mode
    uint32_t reg = (channel - 1) / 2;
    uint32_t shift = ((channel - 1) % 2) * 8;
    tim->ccmr[reg] &= ~(0xFF << shift);
    tim->ccmr[reg] |= (CCMR_PWM1 | CCMR_PRELOAD) << shift;

    // connect the channel to its pin
    uint32_t out = (timer == 1 && IS_COMP) ? CCER_NE : CCER_E;
    tim->ccer &= ~(0xF << ((channel - 1) * 4));
    tim->ccer |= out << ((channel - 1) * 4);
    if (timer == 1) TIM1_BASE->bdtr |= BDTR_MOE;

    // load the buffered values
    tim->cr1 |= CR1_ARPE;
    tim->egr = EGR_UG;
    tim->cr1 |= CR1_CEN;
}

void timer_disable_pwm(uint32_t timer, uint32_t channel) {
    struct tim2_5 *tim = get_timer(timer, channel);
    if (tim == NULL) return;

    tim->ccer &= ~(0xF << ((channel - 1) * 4));
    // only stop the counter if no other channel is using it
    if (tim->ccer == 0) tim->cr1 &= ~CR1_CEN;
}

// dynamically set duty cycle after init timer and pwm mode
// duty cycle sets power of the car
void timer_set_duty_cycle(uint32_t timer, uint32_t channel, uint32_t duty_cycle) {
    struct tim2_5 *tim = get_timer(timer, channel);
    if (tim == NULL || duty_cycle > tim->arr + 1) return;

    tim->ccr[channel - 1] = duty_cycle;
}