/*
 * bat.h
 *
 *  Created on: 2021年9月25日
 *      Author: solos
 */

#ifndef BAT_H_
#define BAT_H_
#include <stdint.h>
#include <stdbool.h>


typedef void (*chrg_data_cb_t)(void);
typedef struct chrg {
	uint8_t stats;
    uint8_t level;
    uint8_t percent;
    uint8_t chg_secs;      // segundos seguidos com o carregador conectado (ate BAT_CHG_CONFIRM_S)
    float  voltage;
	chrg_data_cb_t callback;
} chrg_data_t;

uint8_t bat_get_level(void);
uint8_t bat_get_percent(void);
void chrg_init(void);
bool get_stats(void);
void chrg_set_callback(void *cb);


#endif /* BAT_H_ */
