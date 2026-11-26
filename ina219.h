
#pragma once

#include "driver/i2c_master.h"
#include "esp_err.h"

// Estrutura dos dados do INA219

typedef struct {

    float tensao_v;
    float corrente_ma;
    float potencia_mw;
    float entrada_v;

} ina_dados_t;


// Declaração das funções

esp_err_t ina_iniciar(
    i2c_master_bus_handle_t bus,
    float shunt_ohms
);

esp_err_t ina_ler(ina_dados_t *dados);
