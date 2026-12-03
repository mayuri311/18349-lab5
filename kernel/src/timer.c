/**
 * @file
 *
 * @brief
 *
 * @date
 *
 * @author
 */

#include <unistd.h>
#include <timer.h>
#include <rcc.h>
#include <nvic.h>

#define UNUSED __attribute__((unused))
#define RCC_APB1ENR (1 << 0)
#define TIM_CR1_CEN (1 << 0)
#define TIM_DIER_UIE (1 << 0)
#define TIM_SR_UIF (1 << 0)
#define TIM_EGR_UG (1 << 0)

/** @brief tim2_5 */
struct tim2_5 {
  volatile uint32_t cr1; /**< 00 Control Register 1 */
  volatile uint32_t cr2; /**< 04 Control Register 2 */
  volatile uint32_t smcr; /**< 08 Slave Mode Control */
  volatile uint32_t dier; /**< 0C DMA/Interrupt Enable */
  volatile uint32_t sr; /**< 10 Status Register */
  volatile uint32_t egr; /**< 14 Event Generation */
  volatile uint32_t ccmr[2]; /**< 18-1C Capture/Compare Mode */
  volatile uint32_t ccer; /**< 20 Capture/Compare Enable */
  volatile uint32_t cnt; /**< 24 Counter Register */
  volatile uint32_t psc; /**< 28 Prescaler Register */
  volatile uint32_t arr; /**< 2C Auto-Reload Register */
  volatile uint32_t reserved_1; /**< 30 */
  volatile uint32_t ccr[4]; /**< 34-40 Capture/Compare */
  volatile uint32_t reserved_2; /**< 44 */
  volatile uint32_t dcr; /**< 48 DMA Control Register */
  volatile uint32_t dmar; /**< 4C DMA address for full transfer Register */
  volatile uint32_t or; /**< 50 Option Register */
};

struct tim2_5* const timer_base[] = {(void *)0x0,   // N/A - Don't fill out
                                     (void *)0x0,   // N/A - Don't fill out
                                     (void *)0x40000000, //tim2
                                     (void *)0x40000400, //tim3
                                     (void *)0x40000800, //tim4
                                     (void *)0x40000C00}; //tim5


static const int timer_irq_num[] = {TIM2_INT_NUM, TIM3_INT_NUM, TIM4_INT_NUM, TIM5_INT_NUM};

// starts the timer
// prescalar takes sys clock and divides by that input val (prescalar reg... 0 uses sys clock)
void timer_init(int timer, uint32_t prescalar, uint32_t period) {
  if ((timer < 2 || timer > 5) || prescalar == 0 || period == 0) {
    return;
  }
  struct tim2_5 *tim2_5_reg = timer_base[timer];
  struct rcc_reg_map *rcc = RCC_BASE;

  rcc->apb1_enr |= (RCC_APB1ENR << (timer-2));
  tim2_5_reg->cr1 &= ~TIM_CR1_CEN;
  tim2_5_reg->psc = prescalar - 1;
  tim2_5_reg->arr = period - 1;
  tim2_5_reg->cnt = 0;

  tim2_5_reg->egr = TIM_EGR_UG;
  tim2_5_reg->sr = ~TIM_SR_UIF;

  tim2_5_reg->dier |= TIM_DIER_UIE;
  nvic_irq(timer_irq_num[timer-2], IRQ_ENABLE);
  tim2_5_reg->cr1 |= TIM_CR1_CEN;

}

void timer_disable(UNUSED int timer) {
  if (timer < 2 || timer > 5) {
    return;
  }
  struct tim2_5 *tim2_5_reg = timer_base[timer];
  struct rcc_reg_map *rcc = RCC_BASE;

  tim2_5_reg->cr1 &= ~TIM_CR1_CEN;
  tim2_5_reg->dier &= ~TIM_DIER_UIE;
  tim2_5_reg->sr = ~TIM_SR_UIF;
  nvic_irq(timer_irq_num[timer-2], IRQ_DISABLE);
  nvic_clear_pending(timer_irq_num[timer-2]);

  rcc->apb1_enr &= ~(RCC_APB1ENR << (timer-2));
}

void timer_clear_interrupt_bit(UNUSED int timer) {
  if (timer < 2 || timer > 5) {
    return;
  }
  timer_base[timer]->sr = ~TIM_SR_UIF;
}