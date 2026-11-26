
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "driver/uart.h"
#include "esp_err.h"

// Estrutura de armazenamento dos dados do GPS
typedef struct {

    double latitude;
    double longitude;
    double altitude_m;
    double velocidade_kmh;

    int satelites;

    char horario_utc[16];
    char data_utc[8];

    bool posicao_valida;
    bool altitude_valida;
    bool velocidade_valida;

    uint32_t mensagens_validas;

} gps_dados_t;

// Declaração das funções
esp_err_t gps_iniciar(uart_port_t porta, int rx, int tx);

void gps_atualizar(void);

gps_dados_t gps_ler(void);
