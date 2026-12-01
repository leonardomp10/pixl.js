#ifndef FAKE_SLEEP_H
#define FAKE_SLEEP_H

/* Sleep Mode "Alternative": em vez de entrar em System OFF, fica esperando com a
 * tela apagada e o firmware silenciado, e acorda (reiniciando) com qualquer botao
 * ou campo NFC. Para placas cujo circuito de energia corta a alimentacao em
 * System OFF. Nao retorna. */
void fake_sleep_run(void);

#endif
