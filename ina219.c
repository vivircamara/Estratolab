
#include "ina219.h"

#include <stdint.h>
#include <stddef.h>
#include <math.h>

// Variáveis internas

static i2c_master_dev_handle_t dev;

static float resistencia;


// LEITURA DOS REGISTRADORES

static esp_err_t ler_reg(
    uint8_t reg,
    uint16_t *v
) {

    uint8_t b[2];

    esp_err_t e = i2c_master_transmit_receive(

        dev,
        &reg,
        1,
        b,
        2,
        100
    );

    if (e == ESP_OK) {

        *v = ((uint16_t)b[0] << 8) | b[1];
    }

    return e;
}


// INICIALIZAÇÃO DO INA219

esp_err_t ina_iniciar(
    i2c_master_bus_handle_t bus,
    float shunt_ohms
) {

    if (!bus ||
        !isfinite(shunt_ohms) ||
        shunt_ohms <= 0) {

        return ESP_ERR_INVALID_ARG;
    }

    if (dev) {

        return ESP_ERR_INVALID_STATE;
    }

    // Configuração do dispositivo I2C

    i2c_device_config_t cfg = {

        .dev_addr_length = I2C_ADDR_BIT_LEN_7,

        .device_address = 0x40,

        .scl_speed_hz = 100000
    };

    esp_err_t e = i2c_master_bus_add_device(

        bus,
        &cfg,
        &dev
    );

    if (e != ESP_OK) {

        return e;
    }

    // Configuração dos registradores

    uint8_t config[] = {

        0x00,
        0x39,
        0x9F
    };

    e = i2c_master_transmit(

        dev,
        config,
        sizeof config,
        100
    );

    if (e != ESP_OK) {

        i2c_master_bus_rm_device(dev);

        dev = NULL;

        return e;
    }

    resistencia = shunt_ohms;

    return ESP_OK;
}


// LEITURA DOS DADOS ELÉTRICOS

esp_err_t ina_ler(ina_dados_t *d) {

    if (!d) {

        return ESP_ERR_INVALID_ARG;
    }

    *d = (ina_dados_t) {

        NAN,
        NAN,
        NAN,
        NAN
    };

    if (!dev) {

        return ESP_ERR_INVALID_STATE;
    }

    uint16_t shunt;
    uint16_t bus;

    esp_err_t e;

    // Leitura da tensão do barramento

    e = ler_reg(0x02, &bus);

    if (e != ESP_OK) {

        return e;
    }

    // Verifica se a conversão está pronta

    if (!(bus & 2)) {

        return ESP_ERR_INVALID_STATE;
    }

    // Leitura da tensão no resistor shunt

    e = ler_reg(0x01, &shunt);

    if (e != ESP_OK) {

        return e;
    }

    float vs = (int16_t)shunt * 0.00001f;

    // Verificação da saturação

    if (fabsf(vs) >= 0.3199f) {

        return ESP_ERR_INVALID_STATE;
    }

    // Cálculo da tensão da carga

    d->tensao_v = (bus >> 3) * 0.004f;

    // Cálculo da tensão de entrada

    d->entrada_v = d->tensao_v + vs;

    // Cálculo da corrente em miliampères

    d->corrente_ma =
        vs / resistencia * 1000.0f;

    // Cálculo da potência em miliwatts

    d->potencia_mw =
        d->tensao_v * d->corrente_ma;

    return ESP_OK;
}
