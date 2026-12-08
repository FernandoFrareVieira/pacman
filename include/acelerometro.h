#ifndef ACELEROMETRO_H
#define ACELEROMETRO_H

#include <stdint.h>

typedef struct {
    int16_t ax;
    int16_t ay;
    int16_t az;
    float tilt_x;
    float tilt_y;
    uint8_t ok;
} AcelerometroData_t;

uint8_t Acelerometro_Init(void);
void Acelerometro_Calibrate(void);
uint8_t Acelerometro_Read(AcelerometroData_t *data);

#endif