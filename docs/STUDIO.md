# LukasX Studio 2.1.0

No Windows x64 com OpenGL 4.5, extraia o ZIP inteiro e abra `LukasXStudio.exe`. O Studio abre a tela inicial com projetos recentes e acesso à Oficina do Distrito 07. Se estiver compilando o SDK, o executável fica em `build/`.

## Projetos

Use **Novo projeto**, escolha o nome e a pasta e decida se quer começar com a Oficina. O Studio cria `Projeto.lxproj`, uma cena inicial em `Cenas` e a pasta `Capturas`. Use **Abrir projeto** para reabrir o arquivo `.lxproj`. Em **Cenas do projeto**, escolha uma cena ou crie outra com **Nova cena** e **Salvar**.

## Edição

| Ação | Controle |
| --- | --- |
| Selecionar | Clique em um objeto na lista ou na vista 3D |
| Transladar | W e arraste o eixo X, Y ou Z na vista 3D |
| Rotacionar | E e arraste o anel em torno do eixo Y |
| Dimensionar | R e arraste um dos eixos locais ou digite as dimensões no Inspetor |
| Mover a câmera | Segure o botão direito, mova o mouse e use WASD, Q e E |
| Aproximar, focar e ver de cima | Roda do mouse, F e botão **Superior** |
| Duplicar e excluir | Ctrl+D e Delete |
| Copiar e colar objeto | Ctrl+C e Ctrl+V |
| Aplicar a cor e o material copiados | Ctrl+Shift+V |
| Expandir ou restaurar a vista 3D | F11 |
| Desfazer e refazer | Ctrl+Z e Ctrl+Y |
| Nova cena, abrir, salvar | Ctrl+N, Ctrl+O e Ctrl+S |
| Novo projeto, abrir projeto | Ctrl+Shift+N, Ctrl+Shift+O |
| Foto PNG, iniciar ou parar gravação | F2, F4 |

**Objeto** controla nome, posição, dimensões, rotação Y, cor, material, visibilidade e colisão. **Mundo** controla o ciclo de luz, chuva e ponto inicial. Em **Vista 3D**, ajuste os intervalos de encaixe em metros e graus. **Adicionar → Kit de obras** insere quatro objetos numa operação de desfazer.

Em **Editar → Duplicar em sequência**, escolha a quantidade, o eixo e a distância. Em **Projeto → Importar objetos de outra cena**, selecione um `.lxscene` para trazer seus objetos nas posições originais. O clima e o ponto inicial da cena aberta são preservados. Use **Vista → Câmeras salvas** para voltar a até três enquadramentos da sessão. **Adicionar** também inclui poste metálico, faixa emissiva e contêiner.

**Verificar cena**, na aba **Mundo**, mostra se o ponto inicial está bloqueado e conta colisores ocultos e sobrepostos. Essas sobreposições podem fazer parte da cena. Ative **Colisores** para ver os volumes alinhados aos eixos que a física usa.

**Simular** atualiza a cidade a 120 Hz dentro do editor. **Orbitar** gira a câmera em torno do objeto selecionado ou do ponto em foco. **Salvar e jogar** inicia o Distrito 07 com a cena gravada. No terminal, `LukasXEngine.exe --validate-project arquivo.lxscene` valida o arquivo e o ponto inicial sem abrir uma janela.

## Fotos e vídeos

Na vista 3D, clique em **Foto PNG** ou **Gravar MP4**. Para gravar um giro da câmera, ative **Orbitar** antes de gravar. Clique em **Parar REC** e aguarde a confirmação de salvamento. Use **Captura → Abrir pasta de capturas** para encontrar os arquivos. Em cenas avulsas, a pasta padrão é `Documentos/LukasX Studio/Capturas`.

As fotos e os vídeos capturam a vista 3D por padrão. Ative **Captura → Incluir a interface** para mostrar os painéis do Studio. A gravação usa H.264 em MP4, com vídeo sem áudio, resolução de até 1280 × 720 e alvo de 30 quadros por segundo. A codificação usa o Media Foundation do Windows.

O editor trabalha com até 1.024 objetos estáticos de caixa sobre a cidade existente. A seleção visual usa caixas orientadas. A colisão usa o volume alinhado aos eixos que envolve cada caixa. A edição de terreno, malhas importadas e scripts está fora do escopo desta versão.

## English

Extract the Windows x64 ZIP and open `LukasXStudio.exe`. Choose **Novo projeto** to create a project or **Explorar a Oficina** to open the sample scene. **Foto PNG** saves a viewport image. **Gravar MP4** starts a video-only recording. Stop with **Parar REC** and find the file in the project's `Capturas` folder. **Salvar e jogar** opens the saved scene in Distrito 07.
