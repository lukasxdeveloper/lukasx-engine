# LukasX Engine 2.1.0

## Atualização da 2.1.0

- O carro mantém parte do movimento ao raspar de lado em pedras ou troncos. A colisão verifica a rotação durante o movimento e libera a marcha à ré mesmo quando a roda está virada e a carroceria já encosta no obstáculo.
- Cinco texturas procedurais dão relevo a grama, rochas, casca, folhagem e areia. A folhagem se move com o vento e acompanha as sombras. A estrada da serra usa o material de asfalto e reage à chuva.
- A direção responde mais rápido nas curvas de cidade e volta ao centro mais cedo ao soltar o comando. A assistência diminui conforme a velocidade sobe e perde força em piso solto ou com pneu furado. As rodas dianteiras mostram ângulos diferentes por dentro e por fora da curva. Use **P** no Distrito 07 para experimentar a esquina a 40 km/h.
- Use **G** ou **B** no controle perto de um veículo para subir no teto. **E** e **Y** continuam a entrar no veículo.
- Cada roda amostra a aderência do piso. Asfalto, piso molhado, vegetação e areia afetam a resposta da direção. Policiais a pé podem estourar pneus expostos durante perseguições. Um pneu furado mantém o aro e deixa o carro mais lento, com direção pesada e puxada para o lado.
- Árvores flexionam com a batida e podem cair. A cidade tem mais vegetação e materiais com textura. Os veículos ganharam detalhes de carroceria por modelo.
- Chamas aquecem e ferem quem fica exposto. O jogador tem 150 pontos de vida e os pedestres têm 135.
- **Esc → Settings → Always Day** fixa a iluminação ao meio-dia e salva a preferência entre sessões.

## Lançamento da 2.1.0

- O Distrito 07 alterna entre janela e tela cheia com **Alt+Enter** ou em **Esc → Opções → Tela cheia**.
- O Distrito 07 abre em inglês. Em **Esc → Settings → Language**, é possível alternar para português durante a sessão. O Studio mantém sua interface em português.
- A IA de pedestres considera a trajetória do veículo, o tempo de reação e o espaço para escapar. O jogo verifica o contato antes de aplicar um mergulho defensivo. **F6** demonstra o atropelamento de um NPC com a IA normal.
- A carroceria tem silhuetas e rodas distintas por modelo. Faróis, capô, portas, para-choques, para-lamas dianteiros e rodas reagem de acordo com a região da batida.
- As peças soltas partem da posição da carroceria, conservam parte do movimento do carro e usam massa, rotação, atrito e colisão com o cenário. Peças em repouso podem acordar ao passar um carro.

## LukasX Engine 2.0.0

- O Studio importa objetos de outra cena e cria séries espaçadas nos eixos X, Y e Z. Cada operação pode ser desfeita de uma vez.
- A área de transferência do Studio cola objetos na vista 3D ou aplica somente a cor e o material. Há três posições de câmera por sessão de edição, vista ampliada com F11 e novos modelos de caixa.
- O Distrito 07 tem um menu para abrir o centro, costa, lago, floresta, serra e perseguição. O menu de opções controla chuva, horário, som, sincronia vertical e sensibilidade do mouse durante a sessão.
- Fotos e vídeos podem ser gravados sem o HUD. O jogo continua mostrando os controles e a indicação de gravação na tela.

## LukasX Engine 1.9.1

- A demo do Distrito 07 abre diretamente em `Distrito07.exe`, como aplicativo gráfico do Windows.
- **Esc** ou **Menu** no controle Xbox abre o menu de pausa. O menu aceita mouse, teclado e controle.
- O menu salva fotos PNG, grava vídeos MP4 sem áudio e abre a pasta das capturas. Os arquivos mostram a cena do jogo sem o painel de pausa.
- **Salvar e jogar** no Studio abre o mesmo aplicativo com a cena editada.

## LukasX Engine 1.9.0

- `LukasXStudio.exe` é um aplicativo gráfico do Windows com tela inicial, ícone e projetos recentes.
- A criação de projetos organiza cenas e capturas. O SDK oferece a API `.lxproj`.
- O Studio exporta fotos PNG e vídeos MP4 da vista 3D. A câmera orbital ajuda a gravar a cena.
- O Distrito 07 abre em janela por padrão e inclui atalhos de foto e gravação.

## LukasX Engine 1.8.0

- LukasX Studio, editor de cenas para Windows com vista 3D, inspetor, histórico e manipulação de objetos no espaço.
- API de cenas `.lxscene`, leitura e gravação validadas, integração com CMake e exemplo de carregamento sem GPU.
- Distrito 07 aceita projetos do editor. Objetos podem bloquear pedestres e veículos. A cena também controla iluminação inicial, chuva e ponto inicial do jogador.
- A cena Oficina do Distrito 07 inclui materiais e obstáculos de exemplo. Abra a cena pelo editor ou pelo atalho `Testar-Cena-Editada.cmd`.
- Projetos em caminhos com caracteres acentuados são aceitos no Windows. O comando `--validate-project` verifica a cena antes de iniciar o jogo.

## English

LukasX Studio adds a 3D viewport, object inspector, transform handles, undo and redo, scene validation and playtesting. The SDK reads and writes `.lxscene` projects. Distrito 07 loads their static geometry, weather and starting point. A sample workshop scene is included.

## LukasX Engine 1.7.0

Primeira versão pública do código-fonte da LukasX Engine. Criada por LukasX (LukasX Games).

- Integração CMake com `LukasX::Core` e `LukasX::Renderer` opcionais para projetos externos.
- Exemplo independente que dirige um carro no cenário de curva, usando a simulação a 120 Hz sem janela.
- Relógio de passo fixo compartilhado entre a demo e o SDK.
- Demo portátil para Windows x64, com assets locais, `jogar.cmd`, `--help` e `--version`.
- Diagnóstico de argumentos inválidos e de shaders ausentes antes de abrir uma janela.
- Código original sob licença MIT. Avisos das bibliotecas incluídos no SDK e na demo.

A demo mantém o Distrito 07, a calibração de direção da 1.6.1, o controle Xbox, a ilha, a destruição de veículos, os ragdolls e os cenários de teste.

## English

First public source release of LukasX Engine, created by LukasX (LukasX Games). It adds CMake targets for the simulation and renderer, a standalone headless starter, and a portable Windows x64 build of Distrito 07. The original engine code is MIT licensed. See [SDK.md](SDK.md) for integration and supported targets.
