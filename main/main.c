#include <stdio.h>
#include <stdlib.h> 
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_timer.h"
#include "esp_rom_sys.h" 
#include "esp_log.h"

// ==========================================
// CONFIGURAÇÕES GERAIS
// ==========================================

// --- PREÇO DO PRODUTO ---
#define PRECO_PRODUTO   3   // Quantas fichas custa cada giro?

// --- SENSOR ULTRASSOM ---
#define TRIG_PIN        5
#define ECHO_PIN        16
#define DIST_GATILHO    10.0 // Distância (cm) para considerar moeda

// --- SERVOS ---
#define PIN_S1          26 // Ângulo
#define PIN_S2          27 // Ângulo
#define PIN_S3          32 // 360
#define PIN_S4          33 // 360

// --- BOTÕES ---
#define PIN_B1          18
#define PIN_B2          19
#define PIN_B3          21
#define PIN_B4          22

// --- PWM CONFIG ---
#define LEDC_MODE       LEDC_LOW_SPEED_MODE
#define LEDC_TIMER      LEDC_TIMER_0
#define LEDC_RES        LEDC_TIMER_13_BIT
#define LEDC_FREQ       50

// --- PARAMETROS SERVOS ---
#define ANG_INICIAL     5
#define ANG_FINAL       105
#define ROT_PARADO      1500 // Ajuste se precisar (drift)
#define ROT_GIRAR       500

// ==========================================
// VARIÁVEIS GLOBAIS
// ==========================================
volatile int saldo_global = 0;          // Saldo de fichas
volatile int servo_busy[4] = {0,0,0,0}; // Proteção de ocupado

// ==========================================
// FUNÇÕES AUXILIARES (Hardware)
// ==========================================

void setup_ultrassom() {
    gpio_set_direction(TRIG_PIN, GPIO_MODE_OUTPUT);
    gpio_set_direction(ECHO_PIN, GPIO_MODE_INPUT);
    gpio_set_level(TRIG_PIN, 0);
}

float ler_distancia_cm() {
    gpio_set_level(TRIG_PIN, 1);
    esp_rom_delay_us(10);
    gpio_set_level(TRIG_PIN, 0);

    int timeout = 0;
    while (gpio_get_level(ECHO_PIN) == 0) {
        if (timeout++ > 5000) return -1.0;
        esp_rom_delay_us(1);
    }

    int64_t start = esp_timer_get_time();
    while (gpio_get_level(ECHO_PIN) == 1) {
        if ((esp_timer_get_time() - start) > 25000) break;
    }
    int64_t end = esp_timer_get_time();
    return (float)(end - start) / 58.0;
}

uint32_t us_to_duty(int us) {
    return (uint32_t)((uint64_t)us * 8191 * 50 / 1000000);
}

void set_servo_raw(int channel, int us) {
    ledc_set_duty(LEDC_MODE, channel, us_to_duty(us));
    ledc_update_duty(LEDC_MODE, channel);
}

void set_servo_angle(int channel, int angle) {
    int us = 500 + (int)((float)angle / 180.0 * 2000.0);
    set_servo_raw(channel, us);
}

// ==========================================
// TAREFAS (TASKS)
// ==========================================

// --- TASK 1: MOEDEIRO (Roda em paralelo) ---
void task_monitorar_moedas(void *pvParams) {
    bool moeda_em_transito = false;
    printf(">> MOEDEIRO ATIVO. Insira %d moedas para comprar.\n", PRECO_PRODUTO);

    while(1) {
        float dist = ler_distancia_cm();

        if (dist > 0.1 && dist < 400) {
            // Detectou moeda (Distância diminuiu)
            if (dist < DIST_GATILHO && !moeda_em_transito) {
                moeda_em_transito = true;
                printf("[Sensor] Objeto passando...\n");
            }
            // Moeda caiu (Distância voltou ao normal)
            else if (dist > DIST_GATILHO && moeda_em_transito) {
                saldo_global++;
                printf("\n$$$ DEPÓSITO CONFIRMADO! $$$\n");
                printf("SALDO ATUAL: %d fichas\n", saldo_global);
                printf("Preco do item: %d fichas\n\n", PRECO_PRODUTO);
                moeda_em_transito = false;
                vTaskDelay(pdMS_TO_TICKS(500)); // Delay anti-rebote
            }
        }
        vTaskDelay(pdMS_TO_TICKS(40)); // Leitura rápida (~25hz)
    }
}

// --- TASKS DE MOVIMENTO DOS SERVOS ---
typedef struct { int canal; int id; } servo_params_t;

void task_mover_angulo(void *pvParams) {
    servo_params_t *p = (servo_params_t*)pvParams;
    printf(">>> VENDA APROVADA! Liberando Servo %d...\n", p->id + 1);
    
    set_servo_angle(p->canal, ANG_FINAL);
    vTaskDelay(pdMS_TO_TICKS(1000));
    set_servo_angle(p->canal, ANG_INICIAL);
    
    printf("Servo %d finalizado.\n", p->id + 1);
    servo_busy[p->id] = 0;
    free(p);
    vTaskDelete(NULL);
}

void task_mover_continuo(void *pvParams) {
    servo_params_t *p = (servo_params_t*)pvParams;
    printf(">>> VENDA APROVADA! Girando Servo %d...\n", p->id + 1);

    set_servo_raw(p->canal, ROT_GIRAR);
    vTaskDelay(pdMS_TO_TICKS(1000));
    set_servo_raw(p->canal, ROT_PARADO);

    printf("Servo %d finalizado.\n", p->id + 1);
    servo_busy[p->id] = 0;
    free(p);
    vTaskDelete(NULL);
}

// ==========================================
// MAIN (Lógica de Vendas)
// ==========================================
void app_main(void) {
    setup_ultrassom();

    // 1. Config PWM
    ledc_timer_config_t timer_conf = {.speed_mode=LEDC_MODE, .timer_num=LEDC_TIMER, .duty_resolution=LEDC_RES, .freq_hz=LEDC_FREQ, .clk_cfg=LEDC_AUTO_CLK};
    ledc_timer_config(&timer_conf);

    int pinos_servos[4] = {PIN_S1, PIN_S2, PIN_S3, PIN_S4};
    int pos_inicial[4];
    
    // Define posições iniciais
    pos_inicial[0] = 500 + (int)((float)ANG_INICIAL / 180.0 * 2000.0);
    pos_inicial[1] = 500 + (int)((float)ANG_INICIAL / 180.0 * 2000.0);
    pos_inicial[2] = ROT_PARADO;
    pos_inicial[3] = ROT_PARADO;

    for(int i=0; i<4; i++) {
        ledc_channel_config_t ch = {.speed_mode=LEDC_MODE, .channel=i, .timer_sel=LEDC_TIMER, .gpio_num=pinos_servos[i], .duty=us_to_duty(pos_inicial[i]), .hpoint=0};
        ledc_channel_config(&ch);
    }

    // 2. Config Botões
    gpio_config_t btn_conf = {
        .pin_bit_mask = (1ULL<<PIN_B1)|(1ULL<<PIN_B2)|(1ULL<<PIN_B3)|(1ULL<<PIN_B4),
        .mode = GPIO_MODE_INPUT, .pull_up_en = 1
    };
    gpio_config(&btn_conf);

    // 3. INICIA O MOEDEIRO EM PARALELO
    xTaskCreate(task_monitorar_moedas, "Moedeiro", 2048, NULL, 5, NULL);

    int last_st[4] = {1,1,1,1};
    int pinos_btn[4] = {PIN_B1, PIN_B2, PIN_B3, PIN_B4};

    while(1) {
        for(int i=0; i<4; i++) {
            int leitura = gpio_get_level(pinos_btn[i]);

            // Se apertou botão E servo livre
            if(leitura == 0 && last_st[i] == 1 && servo_busy[i] == 0) {
                
                // --- VERIFICAÇÃO DE SALDO ---
                if (saldo_global >= PRECO_PRODUTO) {
                    // Tem saldo! Vende.
                    saldo_global -= PRECO_PRODUTO; // Desconta
                    servo_busy[i] = 1;             // Trava servo

                    servo_params_t *p = malloc(sizeof(servo_params_t));
                    p->canal = i; p->id = i;

                    if(i < 2) xTaskCreate(task_mover_angulo, "MoveAng", 2048, p, 5, NULL);
                    else      xTaskCreate(task_mover_continuo, "Move360", 2048, p, 5, NULL);

                    printf("-> Saldo Restante: %d\n", saldo_global);

                } else {
                    // Não tem saldo!
                    printf("\n[X] SALDO INSUFICIENTE!\n");
                    printf("Precisa de: %d | Voce tem: %d\n", PRECO_PRODUTO, saldo_global);
                    printf("Insira mais moedas.\n\n");
                }
            }
            last_st[i] = leitura;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}
