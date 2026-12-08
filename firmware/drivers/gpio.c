/*
 * GPIO driver - direct register access.
 *
 * Each port is a block of 0x400 bytes on AHB1 starting at GPIOA (0x4002_0000),
 * so the port index (A=0, B=1, ...) also gives the RCC_AHB1ENR enable bit.
 *
 * MODER/OSPEEDR/PUPDR use 2 bits per pin, OTYPER 1 bit, AFR 4 bits
 * (AFR[0] = pins 0-7, AFR[1] = pins 8-15).
 */

#include "gpio.h"

void gpio_clock_enable(GPIO_TypeDef *port)
{
    uint32_t index = ((uint32_t)port - GPIOA_BASE) / 0x400UL;
    RCC->AHB1ENR |= (1UL << index);
    /* ES0298: a dummy read gives the clock time to reach the peripheral
       before the first register access. */
    (void)RCC->AHB1ENR;
}

void gpio_set_mode(GPIO_TypeDef *port, uint32_t pin, gpio_mode_t mode)
{
    uint32_t moder = port->MODER;
    moder &= ~(3UL << (pin * 2U));
    moder |= ((uint32_t)mode << (pin * 2U));
    port->MODER = moder;
}

void gpio_set_otype(GPIO_TypeDef *port, uint32_t pin, gpio_otype_t otype)
{
    if (otype == GPIO_OTYPE_OPENDRAIN) {
        port->OTYPER |= (1UL << pin);
    } else {
        port->OTYPER &= ~(1UL << pin);
    }
}

void gpio_set_speed(GPIO_TypeDef *port, uint32_t pin, gpio_speed_t speed)
{
    uint32_t ospeedr = port->OSPEEDR;
    ospeedr &= ~(3UL << (pin * 2U));
    ospeedr |= ((uint32_t)speed << (pin * 2U));
    port->OSPEEDR = ospeedr;
}

void gpio_set_pull(GPIO_TypeDef *port, uint32_t pin, gpio_pull_t pull)
{
    uint32_t pupdr = port->PUPDR;
    pupdr &= ~(3UL << (pin * 2U));
    pupdr |= ((uint32_t)pull << (pin * 2U));
    port->PUPDR = pupdr;
}

void gpio_set_af(GPIO_TypeDef *port, uint32_t pin, uint32_t af)
{
    uint32_t reg   = pin >> 3;          /* 0 for pins 0-7, 1 for 8-15 */
    uint32_t shift = (pin & 7U) * 4U;
    uint32_t afr = port->AFR[reg];
    afr &= ~(0xFUL << shift);
    afr |= ((af & 0xFUL) << shift);
    port->AFR[reg] = afr;
}

void gpio_write(GPIO_TypeDef *port, uint32_t pin, bool high)
{
    /* BSRR is write-only and atomic: low half sets, high half resets.
       No read-modify-write, so it is safe against interrupts. */
    port->BSRR = high ? (1UL << pin) : (1UL << (pin + 16U));
}

void gpio_toggle(GPIO_TypeDef *port, uint32_t pin)
{
    uint32_t mask = 1UL << pin;
    port->BSRR = (port->ODR & mask) ? (mask << 16U) : mask;
}

bool gpio_read(const GPIO_TypeDef *port, uint32_t pin)
{
    return (port->IDR & (1UL << pin)) != 0U;
}

bool gpio_read_output(const GPIO_TypeDef *port, uint32_t pin)
{
    return (port->ODR & (1UL << pin)) != 0U;
}

bool gpio_clock_is_enabled(const GPIO_TypeDef *port)
{
    uint32_t index = ((uint32_t)port - GPIOA_BASE) / 0x400UL;
    return (RCC->AHB1ENR & (1UL << index)) != 0U;
}

gpio_mode_t gpio_get_mode(const GPIO_TypeDef *port, uint32_t pin)
{
    return (gpio_mode_t)((port->MODER >> (pin * 2U)) & 3U);
}

gpio_otype_t gpio_get_otype(const GPIO_TypeDef *port, uint32_t pin)
{
    return (gpio_otype_t)((port->OTYPER >> pin) & 1U);
}

gpio_speed_t gpio_get_speed(const GPIO_TypeDef *port, uint32_t pin)
{
    return (gpio_speed_t)((port->OSPEEDR >> (pin * 2U)) & 3U);
}

gpio_pull_t gpio_get_pull(const GPIO_TypeDef *port, uint32_t pin)
{
    return (gpio_pull_t)((port->PUPDR >> (pin * 2U)) & 3U);
}

uint32_t gpio_get_af(const GPIO_TypeDef *port, uint32_t pin)
{
    return (port->AFR[pin >> 3] >> ((pin & 7U) * 4U)) & 0xFU;
}
