#include <button.h>
#include <encoder.h>
#include <exti.h>
#include <gpio.h>
#include <printk.h>
#include <rcc.h>

/** @brief EXTI register map. */
struct exti
{
    volatile uint32_t imr;   /**< 00 Interrupt Mask Register */
    volatile uint32_t emr;   /**< 04 Event Mask Register */
    volatile uint32_t rtsr;  /**< 08 Rising trigger Selection */
    volatile uint32_t ftsr;  /**< 0C Falling trigger Selection */
    volatile uint32_t swier; /**< 10 Software Interrupt Event Register */
    volatile uint32_t pr;    /**< 14 Pending Register */
};

/** @brief System Config register map. */
struct syscfg
{
    volatile uint32_t memrmp;  /**< 00 Memory Remap */
    volatile uint32_t pmc;     /**< 04 Peripheral mode configuration */
    volatile uint32_t exti[4]; /**< 08-14 External interrupt configuration */
    volatile uint32_t cmpcr;   /**< 20 Compensation cell control */
};

#define EXTI_BASE (struct exti *)0x40013C00
#define SYSCFG_BASE (struct syscfg *)0x40013800

#define BITS_PER_EXTI 4
#define EXTI_PER_REG 4
#define EXTI_PORT_MASK 0xF

#define RCC_APB2_SYSCFG_EN (1 << 14)

// enables external interrupts on a given GPIO port and channel
// encoder doesn't send speed/position, only on/off signals
// the edges you listen to determine how many ticks you get
// offset of the two signals gives direction
// running count gives position -> PID thread gets speed based on how count changes
void enable_exti(gpio_port port, uint32_t channel, uint32_t edge)
{
    // turn on SYSCFG clock
    struct rcc_reg_map *rcc = RCC_BASE;
    struct syscfg *syscfg = SYSCFG_BASE;
    struct exti *exti = EXTI_BASE;
    uint32_t mask = 1 << channel;
    uint32_t shift = (channel % EXTI_PER_REG) * BITS_PER_EXTI;

    // pick the port
    rcc->apb2_enr |= RCC_APB2_SYSCFG_EN;
    syscfg->exti[channel / EXTI_PER_REG] &= ~(EXTI_PORT_MASK << shift);
    syscfg->exti[channel / EXTI_PER_REG] |= port << shift;

    // pick the edges
    exti->rtsr &= ~mask;
    exti->ftsr &= ~mask;
    if (edge & RISING_EDGE) exti->rtsr |= mask;
    if (edge & FALLING_EDGE) exti->ftsr |= mask;

    exti_clear_pending_bit(channel);
    exti->imr |= mask;
}

// disable external interrupts on given channel
void disable_exti(uint32_t channel)
{
    struct exti *exti = EXTI_BASE;
    exti->imr &= ~(1 << channel);
}

// when entering external interrupt handler
// clear corresponding pending bit of channel in pending reg
void exti_clear_pending_bit(uint32_t channel)
{
    struct exti *exti = EXTI_BASE;
    exti->pr = 1 << channel;
}

int exti_is_pending(uint32_t channel)
{
    struct exti *exti = EXTI_BASE;
    return (exti->pr >> channel) & 1;
}

void exti9_5_irq_handler(void)
{
    encoder_irq_handler_left();
    encoder_irq_handler_right();
    button_irq_handler();
}
