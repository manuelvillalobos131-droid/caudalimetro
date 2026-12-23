
#include "wokwi-api.h"
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    pin_t salida;
    timer_t temporizador;
    double fase;
    bool nivel;
} chip_state_t;

// Perfil de frecuencia variable
static double obtenerFrecuencia(void) {

    double t =
        (get_sim_nanos() % 65000000000ULL)
        / 1000000000.0;

    // Flujo normal
    if (t < 10.0) {
        return 30.0;
    }

    // Disminucion progresiva
    if (t < 30.0) {
        return 30.0 - 25.5 * (t - 10.0) / 20.0;
    }

    // Flujo muy bajo
    if (t < 40.0) {
        return 4.5;
    }

    // Suministro interrumpido
    if (t < 55.0) {
        return 0.0;
    }

    // Recuperacion
    return 30.0;
}

// Generacion de pulsos
static void generarPulso(void *user_data) {

    chip_state_t *chip = user_data;

    double frecuencia = obtenerFrecuencia();

    chip->fase += frecuencia * 0.005;

    bool pulso = false;

    if (chip->fase >= 1.0) {
        chip->fase -= 1.0;
        pulso = true;
    }

    if (pulso != chip->nivel) {
        chip->nivel = pulso;
        pin_write(chip->salida, pulso ? HIGH : LOW);
    }
}

// Inicializacion
void chip_init(void) {

    chip_state_t *chip =
        calloc(1, sizeof(chip_state_t));

    chip->salida = pin_init("OUT", OUTPUT_LOW);

    const timer_config_t config = {
        .callback = generarPulso,
        .user_data = chip
    };

    chip->temporizador = timer_init(&config);

    // Actualizacion cada 5 milisegundos
    timer_start(chip->temporizador, 5000, true);
}
