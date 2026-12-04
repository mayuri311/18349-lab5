#ifndef _EXTI_H_
#define _EXTI_H_

#include <gpio.h>
#include <unistd.h>

#define RISING_EDGE         1
#define FALLING_EDGE        2
#define RISING_FALLING_EDGE 3

// rising edge when pin goes low->high (01)
// falling edge when pin goes high->low (10)
// rising falling edge when pin goes either way (11)

/**
 * @brief Enable an external interrupt
 *
 * @param sel     - The GPIO port for the external interrupt
 * @param channel - The GPIO channel for the external interrupt
 * @param edge    - The ege triggering the interrupt. Must be one of
 * RISING_EDGE, FALLING_EDGE, RISING_FALLING_EDGE
 */
void enable_exti(gpio_port port, uint32_t channel, uint32_t edge);

/**
 * @brief Disable the exti
 *
 * @param channel - The channel to disable
 */
void disable_exti(uint32_t channel);

/**
 * @brief Clear the pending bit for the exti
 *
 * @param channel - The channel of interest
 */
void exti_clear_pending_bit(uint32_t channel);

int exti_is_pending(uint32_t channel);
void exti9_5_irq_handler(void);

#endif /* _EXTI_H_ */
