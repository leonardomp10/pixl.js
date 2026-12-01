/*
 * bat.c
 *
 *  Created on: 2021年9月25日
 *      Author: solos
 */

#include "bat.h"

#include "app_error.h"
#include "app_timer.h"
#include "app_util_platform.h"
#include "boards.h"
#include "nrf.h"
#include "nrf_delay.h"
#include "nrf_drv_ppi.h"
#include "nrf_drv_saadc.h"
#include "nrf_drv_timer.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "nrf_log.h"
#include "nrf_log_ctrl.h"
#include "nrf_log_default_backends.h"

#include "settings.h"

#define ADC_CHANNEL 0

APP_TIMER_DEF(m_chrg_timer);

const float cr2032_voltage_map[] = {2.9, 2.8, 2.7, 2.6, 2.5, 2.4, 2.3, 2.1, 2.0f};
const float lipo_voltage_map[] = {4.1, 3.98, 3.92, 3.87, 3.8, 3.7, 3.6, 3.5, 3.4};

#define BAT_LEVEL_NUM 9

void saadc_callback(nrf_drv_saadc_evt_t const *p_event) { NRF_LOG_INFO("ADC event: %d", p_event->type); }

chrg_data_t chrg = {0};

static void bat_measure(chrg_data_t *p_chrg);

void chrg_read(void *p_context) {
    uint8_t old_stats = chrg.stats;
    uint8_t old_level = chrg.level;
    uint8_t old_percent = chrg.percent;
    bat_measure(&chrg);
    if ((old_level != chrg.level || old_stats != chrg.stats || old_percent != chrg.percent) && chrg.callback != NULL) {
        chrg.callback();
    }
}

void chrg_set_callback(void *cb) { chrg.callback = cb; }

bool get_stats(void) {
    if (!settings_get_data()->bat_mode) {
        return false;
    }
    return chrg.stats == 0;
}

void chrg_init(void) {
    ret_code_t err_code;

    if (settings_get_data()->bat_mode) {
        nrf_gpio_cfg_input(CHRG_PIN, NRF_GPIO_PIN_PULLUP);
    }

    // measure once
    bat_measure(&chrg);

    err_code = app_timer_create(&m_chrg_timer, APP_TIMER_MODE_REPEATED, chrg_read);
    APP_ERROR_CHECK(err_code);

    err_code = app_timer_start(m_chrg_timer, APP_TIMER_TICKS(1000), NULL);
    APP_ERROR_CHECK(err_code);
}

void saadc_init(void) {
    ret_code_t err_code;

    nrf_saadc_channel_config_t channel_config = NRF_DRV_SAADC_DEFAULT_CHANNEL_CONFIG_SE(
        settings_get_data()->bat_mode ? NRF_SAADC_INPUT_AIN0 : NRF_SAADC_INPUT_VDD);

    err_code = nrf_drv_saadc_init(NULL, saadc_callback);
    APP_ERROR_CHECK(err_code);

    err_code = nrf_drv_saadc_channel_init(ADC_CHANNEL, &channel_config);
    APP_ERROR_CHECK(err_code);
}

void saadc_uninit(void) {
    nrfx_saadc_channel_uninit(ADC_CHANNEL);
    nrf_drv_saadc_uninit();
}

uint8_t bat_get_level(void) { return chrg.level; }

uint8_t bat_get_percent(void) { return chrg.percent; }

/* Porcentagem: interpolacao linear entre os mesmos 9 pontos de tensao usados
 * originalmente para o icone (cada intervalo = 12,5%). */
static uint8_t bat_voltage_to_percent(const float *map, float v) {
    if (v >= map[0]) return 100;
    if (v <= map[BAT_LEVEL_NUM - 1]) return 0;
    for (uint32_t i = 0; i < BAT_LEVEL_NUM - 1; i++) {
        if (v >= map[i + 1]) {
            float frac = (v - map[i + 1]) / (map[i] - map[i + 1]);
            return (uint8_t)(((BAT_LEVEL_NUM - 2 - i) + frac) * 100.0f / (BAT_LEVEL_NUM - 1) + 0.5f);
        }
    }
    return 0;
}

#define BAT_SAMPLES 16      // leituras do ADC por medicao (media)
#define BAT_SMOOTH 0.2f      // peso de cada medicao nova na suavizacao
#define BAT_CHG_CONFIRM_S 10 // segundos seguidos com o cabo para a porcentagem poder subir

void bat_measure(chrg_data_t *p_chrg) {
    nrf_saadc_value_t adc_value;
    ret_code_t err_code;
    int32_t sum = 0;

    // 1) media de varias leituras: reduz o ruido do ADC
    saadc_init();
    for (uint32_t i = 0; i < BAT_SAMPLES; i++) {
        err_code = nrfx_saadc_sample_convert(ADC_CHANNEL, &adc_value);
        APP_ERROR_CHECK(err_code);
        sum += adc_value;
    }
    saadc_uninit();

    const float *p_voltage_map;
    float voltage = 3.6f / 1024 * ((float)sum / BAT_SAMPLES);
    if (settings_get_data()->bat_mode) { // lipo mode
        p_voltage_map = lipo_voltage_map;
        voltage *= 1.451f;
    } else { // cr2032 mode
        p_voltage_map = cr2032_voltage_map;
    }

    // 2) suavizacao no tempo: picos de consumo nao aparecem
    //    (p_chrg->voltage guarda a tensao suavizada; 0 = primeira medicao)
    bool first = (p_chrg->voltage <= 0.0f);
    if (first) {
        p_chrg->voltage = voltage;
    } else {
        p_chrg->voltage += (voltage - p_chrg->voltage) * BAT_SMOOTH;
    }

    p_chrg->stats = nrf_gpio_pin_read(CHRG_PIN);

    // 3) porcentagem monotonica, partindo sempre do valor ja mostrado:
    //    - carregando ha BAT_CHG_CONFIRM_S segundos seguidos: so sobe
    //    - nos demais casos: so desce
    //    (o icone de carregando usa o pino direto e aparece logo; so a
    //     contagem espera, para cabo conectado por instantes nao mexer no numero)
    if (get_stats()) {
        if (p_chrg->chg_secs < BAT_CHG_CONFIRM_S) p_chrg->chg_secs++;
    } else {
        p_chrg->chg_secs = 0;
    }
    uint8_t percent = bat_voltage_to_percent(p_voltage_map, p_chrg->voltage);
    if (first) {
        p_chrg->percent = percent;
    } else if (p_chrg->chg_secs >= BAT_CHG_CONFIRM_S ? (percent > p_chrg->percent) : (percent < p_chrg->percent)) {
        p_chrg->percent = percent;
    }

    // icone derivado da porcentagem: os dois sempre concordam
    p_chrg->level = (uint8_t)(p_chrg->percent * (BAT_LEVEL_NUM - 1) / 100);
}
