
#include "gps.h"
#include "esp_timer.h"

#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#include <stdio.h>

// Variáveis internas do módulo
static uart_port_t porta_gps;

static bool iniciado;

static char linha[128];
static size_t n;

static gps_dados_t dados;

static int64_t t_pos;
static int64_t t_alt;
static int64_t t_vel;


// CONVERSÃO DAS COORDENADAS GEOGRÁFICAS

static double coordenada(
    const char *s,
    char hemisferio,
    bool lat
) {
    char *fim;

    double v = strtod(s, &fim);

    if (!*s || *fim || !isfinite(v) ||
        v < 0 || v > 18060) {

        return NAN;
    }

    int graus = (int)(v / 100);

    double min = v - graus * 100;

    double r = graus + min / 60;

    if (min >= 60 || r > (lat ? 90 : 180)) {
        return NAN;
    }

    if (hemisferio == (lat ? 'S' : 'W')) {
        return -r;
    }

    return hemisferio == (lat ? 'N' : 'E')
           ? r : NAN;
}


// CONVERSÃO DE TEXTO PARA NÚMERO

static double numero(const char *s) {

    char *fim;

    double v = strtod(s, &fim);

    return *s && !*fim && isfinite(v)
           ? v : NAN;
}


// ARMAZENAMENTO DA POSIÇÃO

static void posicao(char **f, int i) {

    dados.latitude =
        coordenada(f[i], f[i + 1][0], true);

    dados.longitude =
        coordenada(f[i + 2], f[i + 3][0], false);

    dados.posicao_valida =
        isfinite(dados.latitude) &&
        isfinite(dados.longitude);

    t_pos = esp_timer_get_time();
}


// INTERPRETAÇÃO DAS MENSAGENS NMEA

static void interpretar(char *s) {

    char *asterisco = strchr(s, '*');

    // Verifica a estrutura da mensagem

    if (*s != '$' ||
        !asterisco ||
        strlen(asterisco) != 3 ||
        !isxdigit((unsigned char)asterisco[1]) ||
        !isxdigit((unsigned char)asterisco[2])) {

        return;
    }

    // Validação do checksum

    unsigned char soma = 0;

    for (char *p = s + 1; p < asterisco; ++p) {

        soma ^= (unsigned char)*p;
    }

    if (soma != strtoul(asterisco + 1, NULL, 16)) {
        return;
    }

    dados.mensagens_validas++;

    *asterisco = '\0';

    // Separa os campos da mensagem

    char *f[24];

    int nf = 1;

    f[0] = s + 1;

    for (char *p = s + 1; *p && nf < 24; ++p) {

        if (*p == ',') {

            *p = '\0';

            f[nf++] = p + 1;
        }
    }

    if (strlen(f[0]) != 5) {
        return;
    }


    // MENSAGEM GGA
    // Posição, altitude e satélites

    if (!strcmp(f[0] + 2, "GGA") && nf >= 10) {

        snprintf(
            dados.horario_utc,
            sizeof dados.horario_utc,
            "%s",
            f[1]
        );

        dados.satelites = atoi(f[7]);

        if (atoi(f[6]) > 0) {

            posicao(f, 2);

            dados.altitude_m = numero(f[9]);

            dados.altitude_valida =
                isfinite(dados.altitude_m);

            t_alt = esp_timer_get_time();

        } else {

            dados.posicao_valida = false;
            dados.altitude_valida = false;
        }
    }


    // MENSAGEM RMC
    // Posição, velocidade, data e horário

    else if (!strcmp(f[0] + 2, "RMC") &&
             nf >= 10) {

        snprintf(
            dados.horario_utc,
            sizeof dados.horario_utc,
            "%s",
            f[1]
        );

        snprintf(
            dados.data_utc,
            sizeof dados.data_utc,
            "%s",
            f[9]
        );

        if (!strcmp(f[2], "A")) {

            posicao(f, 3);

            // Conversão de nós para km/h

            dados.velocidade_kmh =
                numero(f[7]) * 1.852;

            dados.velocidade_valida =
                isfinite(dados.velocidade_kmh);

            t_vel = esp_timer_get_time();

        } else {

            dados.posicao_valida = false;
            dados.velocidade_valida = false;
        }
    }
}


// INICIALIZAÇÃO DO GPS

esp_err_t gps_iniciar(
    uart_port_t porta,
    int rx,
    int tx
) {

    if (iniciado) {
        return ESP_ERR_INVALID_STATE;
    }

    uart_config_t cfg = {

        .baud_rate = 9600,

        .data_bits = UART_DATA_8_BITS,

        .parity = UART_PARITY_DISABLE,

        .stop_bits = UART_STOP_BITS_1,

        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,

        .source_clk = UART_SCLK_DEFAULT
    };

    esp_err_t e = uart_param_config(porta, &cfg);

    if (e != ESP_OK) {
        return e;
    }

    e = uart_set_pin(
        porta,
        tx,
        rx,
        UART_PIN_NO_CHANGE,
        UART_PIN_NO_CHANGE
    );

    if (e != ESP_OK) {
        return e;
    }

    e = uart_driver_install(
        porta,
        2048,
        0,
        0,
        NULL,
        0
    );

    if (e == ESP_OK) {

        porta_gps = porta;
        iniciado = true;
    }

    return e;
}


// RECEBIMENTO CONTÍNUO DOS DADOS

void gps_atualizar(void) {

    if (!iniciado) {
        return;
    }

    uint8_t buf[128];

    int qtd;

    while (
        (qtd = uart_read_bytes(
            porta_gps,
            buf,
            sizeof buf,
            0
        )) > 0
    ) {

        for (int i = 0; i < qtd; i++) {

            char c = buf[i];

            if (c == '$') {

                n = 0;
                linha[n++] = c;

            } else if (c == '\n') {

                if (n) {

                    linha[n] = '\0';

                    interpretar(linha);
                }

                n = 0;

            } else if (c != '\r' && n) {

                if (n < sizeof linha - 1) {

                    linha[n++] = c;

                } else {

                    n = 0;
                }
            }
        }
    }
}


// DISPONIBILIZAÇÃO DOS DADOS COLETADOS

gps_dados_t gps_ler(void) {

    gps_dados_t r = dados;

    int64_t agora = esp_timer_get_time();

    // Verifica se os dados são recentes

    r.posicao_valida &=
        agora - t_pos < 3000000;

    r.altitude_valida &=
        agora - t_alt < 3000000;

    r.velocidade_valida &=
        agora - t_vel < 3000000;

    if (!r.posicao_valida) {

        r.latitude = NAN;
        r.longitude = NAN;
    }

    if (!r.altitude_valida) {
        r.altitude_m = NAN;
    }

    if (!r.velocidade_valida) {
        r.velocidade_kmh = NAN;
    }

    return r;
}
