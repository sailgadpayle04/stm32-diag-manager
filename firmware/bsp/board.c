#include "board.h"
#include "gpio.h"
#include "rcc.h"
#include "uart.h"

/* ---- LED ---------------------------------------------------------------- */

static void led_init(void)
{
    gpio_clock_enable(BOARD_LED_PORT);
    gpio_write(BOARD_LED_PORT, BOARD_LED_PIN, false);   /* defined level first */
    gpio_set_otype(BOARD_LED_PORT, BOARD_LED_PIN, GPIO_OTYPE_PUSHPULL);
    gpio_set_speed(BOARD_LED_PORT, BOARD_LED_PIN, GPIO_SPEED_LOW);
    gpio_set_pull(BOARD_LED_PORT, BOARD_LED_PIN, GPIO_PULL_NONE);
    gpio_set_mode(BOARD_LED_PORT, BOARD_LED_PIN, GPIO_MODE_OUTPUT);
}

void board_led_set(bool on)  { gpio_write(BOARD_LED_PORT, BOARD_LED_PIN, on); }
void board_led_toggle(void)  { gpio_toggle(BOARD_LED_PORT, BOARD_LED_PIN); }
bool board_led_get(void)     { return gpio_read_output(BOARD_LED_PORT, BOARD_LED_PIN); }

/* ---- Button with debounce state machine ---------------------------------
 *
 *            raw=pressed               stable for DEBOUNCE_MS
 *  RELEASED ------------> PRESS_WAIT -----------------------> PRESSED (event)
 *     ^                      | raw=released                     |
 *     |<---------------------+                                  | raw=released
 *     |        stable for DEBOUNCE_MS                           v
 *     +--------------------------------------------------- RELEASE_WAIT
 *                                   raw=pressed -> back to PRESSED
 */

typedef enum {
    BTN_RELEASED,
    BTN_PRESS_WAIT,
    BTN_PRESSED,
    BTN_RELEASE_WAIT,
} btn_state_t;

static btn_state_t s_btn_state = BTN_RELEASED;
static uint32_t    s_btn_t0;
static bool        s_btn_event;

static void button_init(void)
{
    gpio_clock_enable(BOARD_BTN_PORT);
    gpio_set_mode(BOARD_BTN_PORT, BOARD_BTN_PIN, GPIO_MODE_INPUT);
    gpio_set_pull(BOARD_BTN_PORT, BOARD_BTN_PIN, GPIO_PULL_NONE);  /* R30 on board */
}

bool board_button_raw(void)
{
    return !gpio_read(BOARD_BTN_PORT, BOARD_BTN_PIN);   /* active low */
}

void board_button_poll(uint32_t now_ms)
{
    bool raw = board_button_raw();

    switch (s_btn_state) {
    case BTN_RELEASED:
        if (raw) {
            s_btn_state = BTN_PRESS_WAIT;
            s_btn_t0 = now_ms;
        }
        break;
    case BTN_PRESS_WAIT:
        if (!raw) {
            s_btn_state = BTN_RELEASED;              /* glitch */
        } else if ((now_ms - s_btn_t0) >= BOARD_BTN_DEBOUNCE_MS) {
            s_btn_state = BTN_PRESSED;
            s_btn_event = true;
        }
        break;
    case BTN_PRESSED:
        if (!raw) {
            s_btn_state = BTN_RELEASE_WAIT;
            s_btn_t0 = now_ms;
        }
        break;
    case BTN_RELEASE_WAIT:
        if (raw) {
            s_btn_state = BTN_PRESSED;               /* bounce on release */
        } else if ((now_ms - s_btn_t0) >= BOARD_BTN_DEBOUNCE_MS) {
            s_btn_state = BTN_RELEASED;
        }
        break;
    default:
        s_btn_state = BTN_RELEASED;
        break;
    }
}

bool board_button_take_press(void)
{
    bool ev = s_btn_event;
    s_btn_event = false;
    return ev;
}

bool board_button_is_pressed(void)
{
    return (s_btn_state == BTN_PRESSED) || (s_btn_state == BTN_RELEASE_WAIT);
}

/* ---- Virtual COM port (USART2 -> ST-LINK) -------------------------------- */

uint32_t board_vcp_init(uint32_t baud)
{
    gpio_clock_enable(BOARD_VCP_PORT);

    /* PA2 = TX: AF push-pull. PA3 = RX: AF with pull-up so the line idles
       high if the ST-LINK side is not driving it. */
    gpio_set_af(BOARD_VCP_PORT, BOARD_VCP_TX_PIN, BOARD_VCP_AF);
    gpio_set_af(BOARD_VCP_PORT, BOARD_VCP_RX_PIN, BOARD_VCP_AF);
    gpio_set_otype(BOARD_VCP_PORT, BOARD_VCP_TX_PIN, GPIO_OTYPE_PUSHPULL);
    gpio_set_speed(BOARD_VCP_PORT, BOARD_VCP_TX_PIN, GPIO_SPEED_MEDIUM);
    gpio_set_pull(BOARD_VCP_PORT, BOARD_VCP_RX_PIN, GPIO_PULL_UP);
    gpio_set_mode(BOARD_VCP_PORT, BOARD_VCP_TX_PIN, GPIO_MODE_AF);
    gpio_set_mode(BOARD_VCP_PORT, BOARD_VCP_RX_PIN, GPIO_MODE_AF);

    RCC->APB1ENR |= RCC_APB1ENR_USART2EN;
    (void)RCC->APB1ENR;

    return uart_init(BOARD_VCP_UART, rcc_get_pclk1(), baud);
}

/* ---- Board init ----------------------------------------------------------- */

void board_init(void)
{
    led_init();
    button_init();
}
