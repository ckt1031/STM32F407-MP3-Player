#ifndef APP_CONFIG_H
#define APP_CONFIG_H

typedef struct {
  int volume;
} Config;

/* Volatile access keeps the DMA callback's volume read current. */
volatile Config *config_ref(void);
void config_load(void);
void config_save(void);

#endif
