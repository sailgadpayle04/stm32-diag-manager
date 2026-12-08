#ifndef GPIO_H
#define GPIO_H

#include <stdbool.h>
#include <stdint.h>
#include "stm32f4xx.h"

typedef enum {
    GPIO_MODE_INPUT  = 0U,
    GPIO_MODE_OUTPUT = 1U,
    GPIO_MODE_AF     = 2U,
    GPIO_MODE_ANALOG = 3U,
} gpio_mode_t;

typedef enum {
    GPIO_OTYPE_PUSHPULL  = 0U,
    GPIO_OTYPE_OPENDRAIN = 1U,
} gpio_otype_t;

typedef enum {
    GPIO_SPEED_LOW    = 0U,
    GPIO_SPEED_MEDIUM = 1U,
    GPIO_SPEED_FAST   = 2U,
    GPIO_SPEED_HIGH   = 3U,
} gpio_speed_t;

typedef enum {
    GPIO_PULL_NONE = 0U,
    GPIO_PULL_UP   = 1U,
    GPIO_PULL_DOWN = 2U,
} gpio_pull_t;

void gpio_clock_enable(GPIO_TypeDef *port);

void gpio_set_mode(GPIO_TypeDef *port, uint32_t pin, gpio_mode_t mode);
void gpio_set_otype(GPIO_TypeDef *port, uint32_t pin, gpio_otype_t otype);
void gpio_set_speed(GPIO_TypeDef *port, uint32_t pin, gpio_speed_t speed);
void gpio_set_pull(GPIO_TypeDef *port, uint32_t pin, gpio_pull_t pull);
void gpio_set_af(GPIO_TypeDef *port, uint32_t pin, uint32_t af);

void gpio_write(GPIO_TypeDef *port, uint32_t pin, bool high);
void gpio_toggle(GPIO_TypeDef *port, uint32_t pin);
bool gpio_read(const GPIO_TypeDef *port, uint32_t pin);
bool gpio_read_output(const GPIO_TypeDef *port, uint32_t pin);

/* Read back the current configuration of a pin. */
bool         gpio_clock_is_enabled(const GPIO_TypeDef *port);
gpio_mode_t  gpio_get_mode(const GPIO_TypeDef *port, uint32_t pin);
gpio_otype_t gpio_get_otype(const GPIO_TypeDef *port, uint32_t pin);
gpio_speed_t gpio_get_speed(const GPIO_TypeDef *port, uint32_t pin);
gpio_pull_t  gpio_get_pull(const GPIO_TypeDef *port, uint32_t pin);
uint32_t     gpio_get_af(const GPIO_TypeDef *port, uint32_t pin);

#endif /* GPIO_H */
