#include "fake_sleep.h"
#include "boards.h"
#include "bsp.h"
#include "nrf.h"
#include "nrf_delay.h"
#include "nrf_gpio.h"
#include "nrf_nvic.h"
#include "nrf_soc.h"

/*
 * Sleep Mode "Alternative": substitui o System OFF para placas cujo circuito de
 * energia corta a alimentacao quando o consumo fica baixo demais.
 *
 * Ao entrar, o resto do firmware e silenciado (todas as interrupcoes da
 * aplicacao desligadas e o app_timer parado). Ficam armados apenas os 3 botoes
 * (SENSE -> evento PORT do GPIOTE) e o campo NFC (FIELDDETECTED do NFCT), com a
 * interrupcao desligada no NVIC; com SEVONPEND ligado, a interrupcao pendente
 * apenas acorda o sd_app_evt_wait(), sem rodar handler.
 *
 * Nao ha despertar periodico: em algumas placas o regulador nao aguenta o salto
 * de consumo ao acordar de um cochilo e o chip pode travar (lockup). Acordando
 * so com botao/NFC, um eventual travamento vira o proprio "acordar".
 *
 * Ao detectar botao ou NFC, reinicia o chip (mesmo efeito do despertar normal).
 */

#define LAST_IRQN FPU_IRQn

static const uint32_t m_buttons[] = BUTTONS_LIST;

static int is_button_pin(uint32_t pin) {
    for (uint32_t i = 0; i < sizeof(m_buttons) / sizeof(m_buttons[0]); i++) {
        if (m_buttons[i] == pin) {
            return 1;
        }
    }
    return 0;
}

static int any_button_pressed(void) {
    for (uint32_t i = 0; i < sizeof(m_buttons) / sizeof(m_buttons[0]); i++) {
        if (nrf_gpio_pin_read(m_buttons[i]) == BUTTONS_ACTIVE_STATE) {
            return 1;
        }
    }
    return 0;
}

static void clear_fpu_exceptions(void) {
#if (__FPU_USED == 1)
    __set_FPSCR(__get_FPSCR() & ~(0x0000009F));
    (void)__get_FPSCR();
#endif
}

static void clear_all_pending(void) {
    for (int i = 0; i <= (int)LAST_IRQN; i++) {
        sd_nvic_ClearPendingIRQ((IRQn_Type)i); /* falha nas reservadas da SoftDevice: ignorado */
    }
}

void fake_sleep_run(void) {
    bsp_board_leds_off();

    /* Espera soltar o botao que eventualmente mandou dormir */
    while (any_button_pressed()) {
        nrf_delay_ms(10);
    }
    nrf_delay_ms(30);

    /* 1) Silencia o firmware: nenhuma interrupcao da aplicacao roda mais */
    for (int i = 0; i <= (int)LAST_IRQN; i++) {
        sd_nvic_DisableIRQ((IRQn_Type)i); /* falha nas reservadas da SoftDevice: ignorado */
    }
    NRF_RTC1->TASKS_STOP = 1; /* app_timer */


    /* Interrupcao desligada + pendente = acorda o sd_app_evt_wait() */
    SCB->SCR |= SCB_SCR_SEVONPEND_Msk;

    /* 2) Botoes: so os 3 botoes ficam com SENSE (os demais pinos poderiam
     *    manter o sinal DETECT alto e esconder o aperto de um botao) */
    for (uint32_t pin = 0; pin < 32; pin++) {
        if (!is_button_pin(pin)) {
            nrf_gpio_cfg_sense_set(pin, NRF_GPIO_PIN_NOSENSE);
        }
    }
    for (uint32_t i = 0; i < sizeof(m_buttons) / sizeof(m_buttons[0]); i++) {
        nrf_gpio_cfg_sense_set(m_buttons[i], NRF_GPIO_PIN_SENSE_LOW);
    }
    NRF_GPIOTE->INTENCLR = 0xFFFFFFFF;
    NRF_GPIOTE->EVENTS_PORT = 0;
    NRF_GPIOTE->INTENSET = GPIOTE_INTENSET_PORT_Msk;

    /* 3) NFC: modo de deteccao de campo */
    NRF_NFCT->INTENCLR = 0xFFFFFFFF;
    NRF_NFCT->TASKS_DISABLE = 1;
    nrf_delay_us(100);
    NRF_NFCT->EVENTS_FIELDDETECTED = 0;
    NRF_NFCT->INTENSET = NFCT_INTENSET_FIELDDETECTED_Msk;
    NRF_NFCT->TASKS_SENSE = 1;


    for (;;) {
        /* Limpa os eventos ANTES de conferir, para nao perder um aperto
         * que aconteca entre a conferencia e a espera */
        NRF_GPIOTE->EVENTS_PORT = 0;
        (void)NRF_GPIOTE->EVENTS_PORT;
        clear_fpu_exceptions();
        clear_all_pending();

        if (any_button_pressed()) {
            nrf_delay_ms(30); /* filtra ruido */
            if (any_button_pressed()) {
                break;
            }
        }
        if (NRF_NFCT->EVENTS_FIELDDETECTED) {
            break;
        }

        sd_app_evt_wait();
    }

    sd_nvic_SystemReset();
    for (;;) {
    }
}
