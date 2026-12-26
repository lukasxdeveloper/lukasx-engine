# Validação de desempenho

## Colisões em rampas e materiais da LukasX Engine 2.1.0

O teste de contato usa uma pedra e um pinheiro reais da serra procedural. A build anterior ficou presa na ré com a direção virada. A atualização completou a manobra e manteve o movimento ao raspar na lateral dos dois obstáculos.

Em asfalto seco, o esportivo a 40 km/h passou de 1,24 a 1,45 rad/s nos primeiros 100 ms de esterço total e de 6,99 a 6,65 m de raio em regime. A aproximadamente 14 km/h, o raio passou de 3,07 a 2,31 m. A 108 km/h, manteve 88,22 m.

Na Radeon 680M, o cenário da serra registrou 121,30 FPS de média, 95,15 FPS no 1% low e 10,57 ms no quadro mais lento. Perfil Equilibrado em 1920 × 1080, três cascatas de 1024², janela oculta, áudio e VSync desligados. A física manteve o passo de 120 Hz.

## Calibração anterior da direção na 2.1.0

No teste do esportivo em asfalto seco, a 40 km/h e com esterço total, a taxa de giro após 100 ms passou de 0,51 para 1,24 rad/s. O raio em regime passou de 7,56 m para 6,99 m, com velocidade lateral de 0,14 m/s. Em asfalto molhado o raio foi 9,63 m. A 108 km/h em asfalto seco, o raio ficou em 88,22 m nas duas compilações.

No Ryzen 7 7735HS com Radeon 680M, o teste da esquina a 1920 × 1080 registrou 150,03 FPS de média, 115,50 FPS no 1% low e 9,49 ms no quadro mais lento. Foram 370 quadros após 74 de aquecimento, com VSync e áudio desligados e janela oculta. O teste integrado completou a curva na faixa correta, sem colisão.

## Atualização da LukasX Engine 2.1.0

Na Radeon 680M com Ryzen 7 7735HS, a cidade a 1920 × 1080 registrou **134,23 FPS de média**, **95,84 FPS no 1% low** e **11,74 ms** no quadro mais lento. O pico de memória residente foi **203,15 MiB**. A execução mediu 480 quadros após 96 de aquecimento, com VSync e áudio desligados e janela oculta.

## Lançamento original da LukasX Engine 2.1.0

Medição local no Ryzen 7 7735HS com Radeon 680M. Perfil Equilibrado, 1920 × 1080, três cascatas de 1024², VSync e áudio desligados, janela oculta. Cada execução mede 480 quadros após 96 de aquecimento. O pico residente é a memória do processo.

| Cenário | FPS médio | 1% low | Pior quadro | Pico residente |
| --- | ---: | ---: | ---: | ---: |
| Cidade, 56 NPCs | 122,17 | 39,52 | 78,38 ms | 200,55 MiB |
| Perseguição | 111,79 | 56,25 | 27,62 ms | 202,27 MiB |
| Atropelamento | 161,53 | 112,69 | 9,35 ms | 199,59 MiB |
| Ejeção e 7 peças destacadas | 131,20 | 84,32 | 12,53 ms | 198,92 MiB |
| Explosão, 12 ragdolls simultâneos | 101,78 | 50,26 | 24,80 ms | 200,71 MiB |

Houve quadros abaixo de 60 FPS na cidade, na perseguição e na explosão. Para repetir, use o executável de benchmark do SDK e altere o nome do cenário.

```powershell
.\build\LukasXEngine.exe --benchmark 480 --scene city --hidden --mute --width 1920 --height 1080 --report city.txt
```

## LukasX Engine 1.8.0

Medição local no Ryzen 7 7735HS com Radeon 680M. Perfil Equilibrado, 1920 × 1080, três cascatas de 1024², áudio e VSync desligados, janela oculta. Cada execução mede 700 quadros após 120 de aquecimento.

| Cenário | FPS médio | 1% low | Pior quadro | Pico residente |
| --- | ---: | ---: | ---: | ---: |
| Cidade, versão 1.7.0 | 137,85 | 109,84 | 11,92 ms | 198,83 MiB |
| Cidade, versão 1.8.0 | 135,33 | 44,85 | 104,93 ms | 199,78 MiB |
| Oficina, versão 1.8.0 | 136,21 | 117,54 | 8,61 ms | 199,33 MiB |

Na Oficina, o carro atingiu a barreira do projeto e o jogo registrou um impacto de 15,07 m/s. A execução da cidade 1.8.0 registrou um pico de 104,93 ms. O FPS mínimo depende do cenário e das condições da execução.

## LukasX Engine 1.7.0

Medição local no Ryzen 7 7735HS com Radeon 680M. Perfil Equilibrado a 1920 × 1080, três cascatas de 1024², VSync desligado, áudio desligado e janela oculta. Cada cenário mede 900 quadros após 120 de aquecimento. O notebook estava na bateria. O pico residente é a memória do processo. O 1% low usa a média dos quadros mais lentos.

| Cenário | FPS médio | 1% low | Pior quadro | Pico residente |
| --- | ---: | ---: | ---: | ---: |
| Cidade, 56 NPCs e 10 veículos civis | 98,32 | 45,35 | 68,68 ms | 202,00 MiB |
| Perseguição | 95,78 | 46,57 | 45,97 ms | 202,45 MiB |
| Explosão, 12 ragdolls simultâneos | 88,05 | 38,36 | 33,67 ms | 201,56 MiB |
| Ejeção, com para-brisa quebrado | 107,29 | 63,49 | 19,73 ms | 200,91 MiB |
| Capotamento, com entrada e recuperação | 135,30 | 77,84 | 17,83 ms | 200,53 MiB |

Os cenários ficaram acima de 60 FPS de média. Os piores quadros ficaram acima de 16,67 ms. A opção `jogar-leve.cmd` usa 1280 × 720 e sombras de 512².

```powershell
.\jogar.cmd --benchmark 900 --scene city --hidden --mute --report city.txt
```

Troque `city` por `pursuit`, `blast`, `crash` ou `rollover` para repetir as outras cenas.

## English

Local results on a Ryzen 7 7735HS with Radeon 680M, on battery, using the 1080p Balanced profile. The run measured 900 frames per scenario after 120 warm-up frames. The 1% low reflects the mean of the slowest frames. Average FPS exceeded 60 in each scene, with frame-time spikes as shown above. Use `jogar-leve.cmd` to start in 720p windowed mode with 512² shadows.
