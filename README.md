# Mini máquina de vendas com ESP32

Protótipo acadêmico de Sistemas Embarcados. O firmware usa C, ESP-IDF e FreeRTOS para detectar fichas com sensor ultrassônico, conferir o saldo e acionar o servomotor do canal selecionado. O console serial mostra o saldo e o resultado da operação.

## Montagem

| Componente | GPIO |
| --- | --- |
| Sensor ultrassônico | TRIG 5, ECHO 16 |
| Botões ativos em nível baixo | 18, 19, 21 e 22 |
| Servos de posição | 26 e 27 |
| Servos de rotação contínua | 32 e 33 |

Confira a tensão do sinal ECHO. Se o sensor fornecer 5 V, use adaptação de nível para a entrada do ESP32. Alimente os servos conforme a especificação do hardware e conecte o terra em comum.

## Compilar e executar

Com o ambiente ESP-IDF ativado, execute na raiz do projeto:

```sh
idf.py set-target esp32
idf.py build
idf.py -p PORTA flash monitor
```

Substitua `PORTA` pela porta serial da placa. O firmware foi revisado por leitura. A compilação e o funcionamento em bancada ainda precisam de validação.

## Autoria

Eduardo Alves, Gabriel Batista e Vinicius Cezar.


## Validação local

Em 30 de novembro de 2026, foram conferidos o arquivo de projeto CMake, a declaração do componente e os GPIOs documentados. A tentativa de executar `idf.py build` parou antes da compilação porque o comando `idf.py` não estava disponível no ambiente. O firmware não foi gravado em uma placa e não houve teste em bancada.
