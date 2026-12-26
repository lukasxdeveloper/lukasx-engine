
# LukasX Engine 1.6.1 / Distrito 07

O Distrito 07 ganhou lanchas pilotáveis, objetos físicos, carga nos veículos e um sistema de procurado. A carga altera o centro de gravidade e o calado. A aderência muda com a superfície, a chuva e a força que cada eixo já está usando para acelerar ou frear.

## Novidades da 1.6.1

- **Empurrão.** A pé, aperte **F** no teclado ou **B** no controle Xbox para empurrar o NPC à sua frente (alcance de ~1,75 m). Ele cai em ragdoll. O empurrão tem animação de braços e tronco e um intervalo de 0,75 s entre um e outro. Agachar no controle passou para **L3** (clique do analógico esquerdo). No teclado continua **Ctrl**.
- **Atropelamento um pouco mais fácil.** O pedestre cai a partir de 2,5 m/s (antes era 3), a área de contato do para-choque ficou alguns centímetros maior e o pulo para desviar começa um pouco mais tarde.
- **Mais carros.** Entraram três modelos: **TAXI** (sempre amarelo, com luminoso no teto), **PICAPE** (caçamba com caixotes) e **CUPE** (esportivo com aerofólio). O trânsito e os carros estacionados agora sorteiam cores de uma paleta de 12. A cidade tem 16 vagas (14 carros e as 2 lanchas). **F4** também passa pelos modelos novos.
- **Direção mais leve.** As rodas da frente esterçam ~9% mais em baixa velocidade e ~6% mais a 75 km/h, então dá para entrar numa rua sem abrir tanto. O escorregamento lateral normal continua igual ao da 1.6.0, sem a derrapagem de volta. O freio de mão continua fazendo drift como antes.
- **Revanche.** Cerca de 1 em cada 3 NPCs é esquentado:
  - **Empurrado com você a pé:** ele levanta, vem atrás e te dá socos. O jab te desequilibra. O soco forte (o terceiro, ou às vezes antes) te derruba em ragdoll. Ele desiste depois de ~15 s, se você se afastar mais de 30 m ou depois de te derrubar.
  - **Atropelado:** se ele sobreviver ao atropelamento (veja o sistema de vida abaixo: acima de ~58 km/h ele morre), ele levanta e vai até a porta do motorista. Se você estiver parado ou devagar, ele abre a porta, te arranca do carro em ragdoll, entra e foge. Na cidade, o carro roubado entra no trânsito e sai acelerando. Você levanta e pode pegar outro carro.
  - **Ele desiste** se você sair acelerando, se afastar demais ou se ele for derrubado de novo. Se você conseguir entrar de volta no carro dele antes da fuga, ele é expulso.
- **Cenas de teste.** **5** abre a briga (um NPC esquentado na sua frente: empurre com F/B). **6** abre o roubo (o carro vem a 9 m/s na direção de um esquentado: deixe bater e espere). No console use `BRIGA` ou `ROUBO`. Os atalhos `testar-briga.cmd` e `testar-roubo.cmd` abrem as cenas direto.
- O painel **F2** mostra a contagem de empurrões, brigas, socos e roubos. Foram adicionados testes em `revenge_tests.cpp`.

### Também na 1.6.1: postes, explosões, polícia a pé e vida

- **Postes que quebram.** Bater num poste a partir de ~23 km/h (6,5 m/s) arranca ele pela base. O poste vira um objeto físico que tomba e rola. O carro perde parte da velocidade (~20%), leva dano e segue em frente. Batidinha devagar continua parando o carro como antes. Os postes quebrados voltam quando você está longe do quarteirão (ou ao trocar de cena).
- **Mais peças que se soltam.** Além do capô, portas, para-choques e rodas, agora quebram os **faróis e lanternas** (viram uma carcaça escura e soltam caco de vidro), caem os **retrovisores** em raspadas laterais e a **tampa do porta-malas** sai em batidas fortes de traseira. Cada peça depende de onde e com que força foi a batida. Rodas saem mais fácil em batidas muito fortes.
- **Vida do carro e explosão.** Todo carro tem 100 de vida e cada batida tira um pouco (mais quanto mais forte). Abaixo de 30 o motor solta **fumaça**. Em 0 o carro **pega fogo** e o HUD avisa "CARRO PEGANDO FOGO / E PARA SAIR". Uns 5 s depois ele **explode**: estrondo, bola de fogo, onda de impacto que derruba e machuca quem estiver perto (~8,5 m), danifica os carros em volta e joga os objetos. Sobra uma **carcaça preta, sem rodas, sem vidros**, que não dá para dirigir nem entrar. Quem está dentro na hora morre. Explodir um carro em que você bateu conta como crime.
- **Vida do personagem e dos NPCs.** Todo mundo tem 100 de vida. Tira vida: soco (jab 9, soco forte 22), empurrão (6, só nos NPCs), atropelamento (cresce com o quadrado da velocidade: ~20 a 22 km/h, morte a partir de ~58 km/h), quedas e pancadas fortes no ragdoll, explosões e batidas fortes dentro do carro (uma batida de 180 km/h numa barreira tira ~55, então de vida cheia você sobrevive, mas não a duas). A barra **VIDA** fica acima do velocímetro e pisca quando está baixa. Fora de briga a vida volta devagar até 60.
  - **NPC morto** fica mole no chão e não levanta mais (e não vem atrás de você). O corpo some depois de um tempo quando ninguém está olhando. Isso substitui a regra antiga de "acima de 60 km/h ele não volta".
  - **Você morrendo:** o controle trava, a tela escurece devagar (~3,5 s), aparece **VOCE MORREU** e você acorda na **porta do hospital** (prédio branco com cruz vermelha e placa H, no bulevar logo ao norte do começo, marcado com **H** no minimapa) com a vida cheia. O nível de procurado zera.
- **Policiais a pé.** Cerca de 1 em cada 11 pedestres é policial (uniforme azul-marinho, boné, distintivo e cinto). Eles não fogem nem precisam ligar: se um policial **vê** você empurrar ou bater em alguém, atropelar ou explodir um carro, você fica procurado na hora. Empurrão que nenhum policial viu não dá nada (ninguém liga pra polícia por um empurrão). Atropelamento visto por civil continua indo pela ligação, como na 1.6.0.
  - **A pé:** com estrela, um policial que te vê de perto vem correndo. Encostou, ele **algema** (mãos para trás, controle travado), a tela escurece, aparece **PRESO** e você aparece na porta da **delegacia** (prédio azul-acinzentado com luzes azuis e placa P, marcado com **P** no minimapa). No máximo 2 policiais vêm atrás de você por vez.
  - **No carro:** se você está parado, o policial dá a volta até a porta do motorista, abre, **te arranca do carro** (mesmo ragdoll do roubo), espera você levantar e algema.
  - **Viatura:** quando uma viatura te encurrala, agora desce um policial da viatura para fazer a prisão (em vez da prisão instantânea da 1.6.0).
  - **Dá para fugir:** o policial corre a 5,4 m/s e você corre a ~6,3 m/s com Shift. Ele desiste se perder você de vista por ~6 s ou se você ficar a mais de 70 m. Para começar uma perseguição sozinho ele precisa te ver a menos de ~24 m.
- **Direção ainda mais leve.** Mais ~13% de esterço a 22 km/h, ~8% a 43 km/h, ~5% a 72 km/h e ~3% a 110 km/h, e a caixa de direção responde um pouco mais rápido. Os limites de giro e de escorregamento não mudaram, então em alta o carro continua firme, sem a derrapagem de volta, e o freio de mão faz o mesmo drift.
- **Cenas de teste novas.** **1** poste (o carro vem a 54 km/h na direção de um poste na calçada), **2** explosão (o carro ao seu lado já está fumaçando e pega fogo: afaste-se), **3** polícia (um policial na esquina e um civil na sua frente: empurre com **F** e depois tente fugir com **Shift**), **4** morte (você está com 25 de vida indo para a barreira). No console: `POSTE`, `EXPLOSAO`, `POLICIA`, `MORTE`. Atalhos: `testar-poste.cmd`, `testar-explosao.cmd`, `testar-policia.cmd` e `testar-morte.cmd`.
- O **F2** ganhou duas linhas: postes quebrados, incêndios, explosões, mortes, a sua vida, a vida do carro, prisões e portas abertas pela polícia. Testes novos em `mayhem_tests.cpp`.

### Também na 1.6.1: polícia armada, socos, barra de vida, cidade-ilha e direção bem mais leve

- **Polícia armada e rendição.** O policial que desce da viatura ou vem atrás de você a pé agora saca a **pistola** (na mão, mirando com as duas mãos) e para a uns 9 m de distância.
  - **Ficou parado ~1,2 s** com a arma apontada (sem tocar no teclado/controle)? Você **ajoelha e levanta as mãos**: "RENDIDO". O policial guarda a arma, vem andando e **algema** (prisão normal, delegacia). Mexeu antes de ser algemado, você levanta e tenta fugir.
  - **Não se rendeu?** Ele grita primeiro (**PARADO!** e depois **MAOS PRA CIMA!** no meio da tela) e uns 2 s depois **atira**: um tiro a cada ~1,1 s, com clarão na boca do cano, traçante e estampido.
  - **Mira:** ~90% de acerto a 6 m com você parado, ~35% a 17 m com você correndo, nunca menos de 15%. Cada tiro tira **15 de vida**; se zerar, é o mesmo fluxo de morte e hospital.
  - **Nunca acerta civil:** ele não atira se tem alguém perto da linha de tiro, nem através de prédio (checa a linha de visão).
- **Bater na polícia.** Agora tem **soco**: **clique esquerdo** ou **Q** no teclado, **RB** no controle (a pé). O soco tira 17 de vida. O empurrão (**F** / **B**) continua jogando em ragdoll. Bater num policial é crime na hora (sobe estrela) e deixa a polícia **hostil por ~40 s**: eles atiram sem avisar. Com vida baixa (36 ou menos) o soco **nocauteia** (ele cai e levanta depois). Em 0 de vida ele **morre**. Vale para civis também.
- **Barra de vida dos NPCs.** Depois de atropelar, empurrar, socar (ou qualquer dano), aparece uma barrinha em cima da cabeça do NPC ou policial por ~4,5 s, que some aos poucos. Cor: **verde, amarelo, vermelho** conforme a vida. Policial tem uma linha azul em cima da barra. Morto mostra a barra vazia por ~1 s e some. A barra é desenhada no HUD, só para quem levou dano, até 60 m.
- **Cidade maior, cercada pelo mar.** O mapa passou de 32×32 para **62×62 quarteirões** (4.464 m de lado). A terra firme ficou com cerca de **1,9× a área** da cidade antiga, e o centro antigo continua igualzinho no meio (mesmos prédios, postes, hospital, delegacia, praia e lagos).
  - **Sem parede invisível:** a cidade agora é uma **ilha** com contorno orgânico: três baías, duas penínsulas ao sul, um cabo a leste, praias de areia que descem para a água e mar em volta de tudo, usando o mesmo sistema de água.
  - A rua acaba na praia: dá para **sair dirigindo da costa direto para o mar** (física de água de sempre). Tem um **píer de madeira** de ~140 m saindo da praia sul (a praia que já existia) mar adentro, com rampa na areia: dá para andar e dirigir nele.
  - Trânsito, viaturas, pedestres, carros estacionados e postes ocupam a ilha toda; o minimapa mostra a areia e o mar.
  - Só lá no fim do mapa, a mais de 150 m de mar aberto depois da praia mais distante, ainda existe um limite do mundo (para a lancha não sair do mapa).
- **Carro bem mais leve pra virar.** ~24% mais esterço a 11 km/h, ~29% a 22 km/h, ~28% a 40 km/h, ~15% a 72 km/h e igual a 108 km/h (menos acima disso). A caixa de direção responde bem mais rápido (constante de 8,6 para 11,5). Em cidade o limite de giro sobe até 60% (some entre 50 e 94 km/h). Resultado: a **40 km/h o raio de curva caiu de ~12 a 13 m para ~8 a 10 m**, e a esquina de 90° sai fácil. O escorregamento lateral normal é o mesmo (sem derrapagem de volta), a estabilidade em alta não mudou e o **freio de mão faz o mesmo drift**. O capotamento continua com o limite antigo.
- **Cenas de teste novas (teclado):** **Y** rendição (policial armado na sua frente: fique parado), **U** tiroteio (mesma cena: corra e ele atira), **I** bater na polícia (um policial bem na sua frente: soque com clique/Q), **O** ilha (na avenida rumo à costa leste: acelere até o mar), **P** curva (a 40 km/h rumo a uma esquina: vire à direita). No console: `RENDICAO`, `TIROTEIO`, `BATER-POLICIA`, `ILHA` (ou `COSTA`), `CURVA`. Atalhos: `testar-rendicao.cmd`, `testar-tiroteio.cmd`, `testar-bater-policia.cmd`, `testar-ilha.cmd` e `testar-curva.cmd`.
- Testes novos em `armed_tests.cpp` (rendição, tiros, dano, polícia apanhando, barra de vida) e `island_tests.cpp` (sem parede, mar em volta, píer, raio de curva a 40 km/h, cena da curva).

### Rodada 4 da 1.6.1: desvirar, ragdoll, personagem, mar perigoso, fôlego, polícia, florestas e montanhas

- **Desvirar o carro.** Capotou? Dá para **balançar** o carro alternando **A/D** (ou o analógico esquerdo, ou até pisando no acelerador/freio) com ele parado. Se ficou preso **2,5 s**, aparece **"CAPOTADO / SEGURE G PARA DESVIRAR"** (no controle, **B**). Segure ~0,35 s e o carro volta sobre as rodas com um empurrão suave (sem estalo, ~0,6 a 1,5 s), tentando os dois lados. Encostado na parede, ele primeiro se **afasta da parede** e então desvira; sem espaço nenhum aparece **BLOQUEADO** (aí é sair do carro com **E**/**Y**). Também foram arrumados: tremedeira ao pousar, carro entrando na parede ou no chão ao desvirar, desvirar em movimento (agora só balança abaixo de ~9 km/h) e o motorista nascendo dentro de alguma coisa ao sair do carro capotado (16 posições testadas). A facilidade de capotar **não mudou**.
- **Ragdoll melhor.**
  - Joelho e cotovelo viraram **dobradiças** de verdade (sem dobrar para trás nem de lado) e o pescoço e a coluna ficaram mais presos. Se uma pancada forte joga um membro além do limite, ele volta na hora (no teste de atropelamento a 50 km/h, o pior erro ficou em **0,05 rad**).
  - Atrito por superfície (asfalto, carro, vidro, parede), sem corpo deslizando como no gelo; resistência de rolagem quando encosta; o corpo **para de tremer** e dorme parado.
  - O impulso do carro é **no ponto do contato** (a perna atingida sai primeiro).
  - O corpo **rola por cima do capô e do para-brisa** (o carro tem cabine e para-brisa inclinado na colisão do ragdoll).
  - **Braços se protegem** na queda (estica os braços na direção do tombo).
  - Levantar: **de barriga para cima** senta e levanta; **de bruços** ajoelha e levanta.
- **Personagem novo.** Mais partes: cinto com fivela, barriga, peito que **respira**, jaqueta aberta por cima da camisa, gola, nariz, orelhas, olhos, **3 estilos de cabelo**, mãos com polegar (fecha o punho no soco), punhos da manga e **sapatos com sola e bico**. Animação: mistura andar/correr, inclinação no sprint e nas curvas, pulo encolhido, aterrissagem com agachadinha, soco com preparo e giro do tronco, guarda com a outra mão. Os NPCs usam o mesmo boneco com roupas, cabelo e pele variados.
- **Mar perigoso.** Longe demais da costa aparece **"AGUAS PERIGOSAS A FRENTE"** e depois **"AGUAS PERIGOSAS / VOLTE"**. Passou do limite, a lancha **começa a encher** (mais rápido quanto mais longe), fica lenta, **afunda de popa e aderna** e, cheia, vai para o fundo: você fica **nadando** ("O BARCO AFUNDOU / NADE ATE A COSTA"). Voltando para perto da costa a água sai devagar. A barra "ALAGADO" no painel mostra o nível.
- **Fôlego na água.** Nadando, a barra de baixo do painel vira **"AR"** (só aparece na água). Nadar gasta, correr nadando (Shift / A) gasta bem mais; em terra ou na lancha recupera. Zerou: você nada com metade da velocidade, **afunda**, perde vida (12/s) e **morre afogado** (mesmo fluxo de morte e hospital). Com o ar cheio: boiando parado dá ~75 s, nadando ~42 s e correndo na água ~19 s.
- **Polícia mais esperta.**
  - **1 estrela:** a viatura de sempre e, se você está a pé, um **policial a pé** com aviso no rádio.
  - **2 estrelas:** as viaturas perseguem, **batem** em você, fazem **PIT** (batida na traseira que te gira) quando você passa de ~40 km/h, tentam **cortar pela frente** e te **encurralam** quando você está devagar.
  - **3+ estrelas:** mais viaturas (até 6 na perseguição), carros mais rápidos e **bloqueios na rua**: duas viaturas atravessadas 2 a 3 cruzamentos à frente.
  - As viaturas seguem as ruas pelos cruzamentos. Perdeu a polícia de vista por 3 s: começa a **busca** (as estrelas piscam, aparece um **círculo no minimapa** que vai crescendo e as viaturas vasculham os cruzamentos ali dentro). Te avistaram de novo, volta a perseguição; ficou escondido o bastante, a busca é encerrada.
  - Sirene com **giroflex de 4 segmentos**, halo e pisca na grade; **rádio** da polícia no HUD ("CENTRAL: ...", "UNIDADE: ..."). Polícia armada, rendição e socos da rodada 3 continuam iguais.
- **Florestas.** Um **parque** no distrito leste e **matas** em volta da cidade e nas penínsulas do sul: ~6.700 árvores (pinheiros, carvalhos, bétulas e arbustos) com tamanho, cor e rotação variados, desenhadas por instâncias com **LOD** (completas até 210 m, um bloco simples até 700 m). Tronco de pinheiro e carvalho **para o carro**; **bétula fina quebra** (cai e volta depois que você se afasta); arbusto você atravessa. As matas têm um relevo suave.
- **Montanhas.** O norte da ilha virou uma **serra** com picos de até ~130 m feita de mapa de altura. Carros e pessoas seguem o relevo (subida puxa o carro para trás, freio segura parado na ladeira, fora da estrada o chão escorrega mais). A **estrada da serra** sai da cidade e sobe ~1,1 km em curvas até ~104 m de altura (rampa máxima de 13%), com faixa central e balizadores. Perto da praia a serra desce suave até o nível do mar e a areia entra na água sem degrau. O minimapa mostra o relevo, as matas e a estrada.
- **Cenas de teste novas (teclado):** **H** desvirar (carro de rodas para cima: espere o aviso e segure **G**), **J** ragdoll (três pessoas na frente do carro a 50 km/h), **K** afundar (lancha na beira das águas perigosas: acelere para fora), **L** afogar (nadando longe da praia com pouco ar), **Z** perseguição (3 estrelas, viaturas e bloqueio), **V** floresta (estrada no meio da mata), **N** montanha (pé da estrada da serra). No console: `DESVIRAR`, `RAGDOLL`, `AFUNDAR`, `AFOGAR`, `PERSEGUICAO` (ou `BLOQUEIO`), `FLORESTA`, `MONTANHA` (ou `SERRA`). Atalhos: `testar-desvirar.cmd`, `testar-ragdoll.cmd`, `testar-afundar.cmd`, `testar-afogar.cmd`, `testar-perseguicao.cmd`, `testar-floresta.cmd` e `testar-montanha.cmd`.
- **Controles novos:** **G** (teclado) / **B** (controle, dirigindo) segura para desvirar.
- Testes novos em `round4_tests.cpp` (7 entradas no ctest: `v4_unflip`, `v4_limits`, `v4_sink`, `v4_drown`, `v4_police`, `v4_trees`, `v4_terrain`). O relatório do benchmark agora mostra o tempo de CPU da simulação e do render separados.

## Jogue primeiro

Abra `Distrito07.exe`. A demo inicia a pé. Pressione **E** ou **Y** para entrar num veículo. Use as teclas da tabela para trocar de cenário e pressione **Esc** para tirar fotos ou gravar. Os scripts `testar-*.cmd` citados nas notas de versões anteriores estão disponíveis no SDK.

No menu **Esc**, **Explorar mapa** abre seis locais e cenários. Mudar de cenário reinicia o estado da partida. Em **Opções**, ajuste o som, a sincronia vertical, a sensibilidade do mouse, a chuva e o horário. As opções valem para a sessão atual. A opção **Captura sem HUD** vem ativada e afeta somente os arquivos exportados.

Use **Alt+Enter** ou **Opções → Tela cheia** para alternar o modo de exibição. A janela volta ao tamanho e à posição anteriores.

**G** ou **B** no controle, perto de um veículo, sobe no teto. Ande sobre o teto ou pule para sair. **E** e **Y** continuam sendo os comandos para entrar. Em **Settings → Always Day**, fixe a iluminação ao meio-dia. A preferência fica salva para a próxima vez que abrir o jogo.

O painel indica pneus furados e exposição ao fogo. Policiais a pé podem atirar em pneus expostos a partir de três estrelas ou após uma agressão. A aderência muda conforme o chão sob cada roda e o carro ainda responde com um pneu furado, com menos tração e direção mais pesada.

| Tecla | Ação |
| --- | --- |
| **F6** | Atropelamento: o carro começa alinhado com um pedestre em movimento. Segure **W**. |
| **F7** | Ejeção pelo para-brisa: o carro começa a cerca de 180 km/h diante de uma barreira baixa. Segure **W**. Use **F3** antes de **F7** para ver os cacos em câmera lenta. |
| **F8** | Explosão: veja até 12 pedestres sendo lançados em direções diferentes. |
| **F10** | Perseguição: comece com duas estrelas, perca a linha de visão e espere a busca terminar. |
| **F11** | Capotamento: comece ao lado de uma perua tombada. Pressione **Y** ou **E** e depois alterne esquerda/direita. |
| **F12** | Impacto entre carros. Mantenha a trajetória e veja o sedã deslizar e girar após o contato. |
| **1** | Poste. O carro vem a 54 km/h na calçada direto num poste. Ele quebra, cai e o carro segue mais devagar. |
| **2** | Explosão. O carro ao seu lado está fumaçando e pega fogo. Afaste-se: em ~6 s ele explode e vira carcaça. |
| **3** | Polícia. Empurre o civil com **F** na frente do policial e ele vem te algemar. Corra com **Shift** para fugir. |
| **4** | Morte. Com 25 de vida, a batida na barreira mata. A tela escurece e você volta na porta do hospital. |
| **5** | Briga. Um NPC esquentado na sua frente. Empurre com **F** e ele revida com socos. |
| **6** | Roubo. O carro vem na direção de um esquentado. Deixe bater e espere ele vir te tirar do carro. |
| **7** | Costa. Entre na água, espere o carro perder velocidade e saia com **E** ou **Y** para nadar. |
| **8** | Lago. O lago menor também pode ser encontrado no quadrante sudoeste do minimapa, na cidade aberta. |
| **9** | Laboratório de peso. Acelere pela fileira de objetos e observe quanto cada impacto freia e desvia o carro. |
| **0** | Lancha. Acelere para planar e use **A/D** ou o analógico esquerdo para fazer curvas. |
| **Y** | Rendição. Um policial armado te enquadra. Fique parado: você ajoelha, levanta as mãos e ele te algema. |
| **U** | Tiroteio. A mesma situação: corra e veja os avisos e os tiros. Pare e você se rende. |
| **I** | Bater na polícia. Um policial bem na sua frente. Soque com **clique esquerdo** ou **Q** (empurre com **F**). |
| **O** | Ilha. Indo para a costa leste da ilha. Acelere e saia da rua direto para o mar. |
| **P** | Curva. Você começa a 40 km/h rumo a uma esquina. Ao chegar perto do cruzamento, vire à direita com **D** ou o analógico. Solte ao alinhar na rua. |
| **C** | Muda a carga do veículo compatível parado, passando por vazio, meia carga e carga máxima. |
| **F3** | Câmera lenta. Pode ser ligada antes de abrir um cenário. |
| **F2** | Telemetria, colisores, ligações do ragdoll e trajetos de navegação. |
| **F9** | Câmera livre: WASD, mouse, Page Up/Down e Shift. |
| **Backspace** | Volta à cidade normal. |

Na cidade, **WASD** anda ou dirige, o **mouse** orbita, **E** entra ou sai, **Espaço** pula ou freia, **F** empurra, **clique esquerdo** ou **Q** dá soco, **Ctrl** agacha e **Shift** corre ou aciona o freio de mão. **A** e **D** alternados recuperam um carro capotado. Com o carro parado e de pé, **F4** alterna esportivo, sedã, caminhão, compacto, perua, SUV, utilitário, táxi, picape e cupê. **R** liga a chuva, **T** avança o dia, **F5** recompila os shaders, **F1** mostra os controles e **Esc** abre o menu para pausar, capturar ou sair. O console abre com **'** ou a tecla grave. Use `WEIGHT`, `BOAT`, `WANTED0` a `WANTED5`, `CLEAR`, `CARGO`, `BRIGA`, `ROUBO`, `POSTE`, `EXPLOSAO`, `POLICIA`, `MORTE`, `RENDICAO`, `TIROTEIO`, `BATER-POLICIA`, `ILHA`, `CURVA` ou o nome em inglês de um cenário.

## Controle Xbox

Conecte o controle ao Windows por USB, Bluetooth ou adaptador Xbox. A demo detecta o controle automaticamente, inclusive se você conectar com o jogo aberto.

| Controle | A pé | No carro |
| --- | --- | --- |
| Analógico esquerdo | Anda com velocidade proporcional | Vira. Se capotado, alterne esquerda/direita para balançar |
| Analógico direito | Orbita a câmera | Orbita a câmera |
| X | Pula | |
| Y | Entra no carro mais próximo ou sobe pela porta exposta | Sai do carro parado |
| A segurado | Corrida controlada | Freio de mão |
| A em toques seguidos | Corre mais rápido e gasta mais fôlego | |
| B | Empurra o NPC da frente | |
| L3 (clicar o analógico esquerdo) | Agacha | |
| RT / LT | | Acelera / freia e engata a ré ao parar |
| RB | Soco | Freio de mão |

**Menu** abre a pausa e as capturas. Dentro da pausa, use o direcional e **A** para escolher ou pressione **X** para voltar ao jogo com os controles na tela. **View** alterna câmera lenta e **LB** volta à cidade. Durante o jogo, no direcional, esquerda testa o atropelamento, direita testa a ejeção, cima testa a explosão e baixo inicia a perseguição.

Para desvirar, faça puxadas firmes, alternando em um ritmo regular. A barra **Impulso** mostra o progresso. Segurar o analógico num lado só não acumula impulso. Se a carroceria não tiver espaço para girar, o HUD informa o bloqueio e você pode sair por um lado livre.

## Build e testes no Windows 11 x64

Instale CMake 3.24+, Visual Studio ou Build Tools com **Desenvolvimento para desktop com C++**, MSVC x64 e um Windows SDK. Use driver com suporte a OpenGL 4.5. GLFW, GLM e o loader GLAD são distribuídos localmente; o build não baixa dependências.

```powershell
.\build.cmd
ctest --test-dir build --output-on-failure
.\build\Distrito07.exe
```

`build.cmd` inicializa o MSVC e chama configure/build Release. A raiz do ZIP da demo já contém `Distrito07.exe`. Edite `assets\shaders` com a demo aberta na raiz do projeto para testar o hot reload. O programa anterior é preservado se o novo shader falhar.

## Diagnóstico da versão 1.0.0

A versão anterior já tinha ECS, câmera com raycast, mapa procedural de 1.152 m por lado, forward PBR com três cascatas de sombra, HUD, áudio de motor, frustum culling e LOD. O carro usava cinemática planar e colisão booleana; o personagem só reagia com molas na pose e IK de passada. Não havia transferência de impulso, NPCs autônomos, solver articulado nem recuperação após queda. Esta versão mantém esses sistemas e estende a simulação e a apresentação.

## Arquitetura e o que funciona

- **Loop e jobs.** Passo fixo de 120 Hz e renderização interpolada. Um pool persistente de dois workers executa o tick de IA e distribui ilhas de ragdoll quando há quatro ou mais ativas. Cada etapa sincroniza antes de usar os resultados; a renderização não lê o estado durante as mutações.
- **Colisões dos NPCs.** Contatos leves bloqueiam antes do gatilho de ragdoll. A varredura usa a fração de tempo do subpasso do carro e termina no primeiro obstáculo sólido. A IA e a cápsula do jogador respeitam pedestres e os veículos estacionados. NPCs caídos ou ocupando um assento saem da atualização de caminhada. O local de recuperação é revalidado durante a animação.
- **Impacto.** A OBB do carro consulta AABBs no grid e obtém normal e ponto de contato. O atropelamento usa varredura contínua relativa à trajetória do pedestre, incluindo os cantos arredondados da OBB. Impulso e rotação nascem da velocidade relativa e da alavanca até o ponto de impacto. Depois do primeiro contato, o ragdoll também colide com a carroceria orientada em movimento. Uma batida no mundo precisa superar 25 m/s de velocidade normal para ejetar o motorista. Batidas fracas amassam o carro sem ejetá-lo.
- **Ragdoll.** Os 17 corpos articulados simulam em subpassos a 240 Hz. Os motores das juntas reagem à trajetória prevista do tronco para estender os braços e recolher a cabeça diante de um contato iminente. A simulação usa limites angulares, atrito, warm starting, sleeping e CCD seletivo. A recuperação mantém os testes de espaço e apoio no piso.
- **Para-brisa.** Uma ejeção frontal testa o trajeto do tronco contra o painel inclinado. No cruzamento, a malha do vidro dá lugar a um vão com fragmentos nas bordas. A quebra emite 54 estilhaços com rotação, gravidade e colisão com o cenário, além de um efeito sonoro próprio. Saídas laterais preservam o para-brisa.
- **Jogador e carro.** A cápsula pode correr, agachar, pular e passar por meios-fios. Catorze carros estacionados aparecem no minimapa e podem ser tomados. NPCs podem usar o assento de carros parados e saem por um ponto livre, inclusive quando o jogador toma o carro. A direção preserva o câmbio, derrapagem e balanço da carroceria. Molas amortecidas controlam o movimento das rodas e a inclinação após impactos. Batidas fortes soltam capô e porta. Colisões laterais podem capotar o carro e ejetar o ocupante.
- **Recuperação do carro.** A subida usa pontos no chassi para aproximação, apoio, soleira e banco. A cápsula revalida o espaço durante a subida. O analógico alimenta uma mola angular com golpes alternados. A trajetória de rotação verifica cenário e outros veículos antes de desvirar. O ragdoll recebe contato e velocidade tangencial da carroceria durante o giro.
- **Suspensão e direção.** Quatro sondas verticais detectam piso e meios-fios. A direção tem pouca deriva em curvas normais e derrapagem mais forte ao acionar o freio de mão. A carga nos eixos e a aderência disponível limitam aceleração, frenagem e curvas. No painel **F2**, **G CURVA** estima a aceleração lateral pela velocidade e pela taxa de giro. O limite de capotamento continua usando a calibração do chassi.
- **Impacto entre carros.** A colisão aplica impulso normal e atrito de acordo com a massa, a inércia e a posição do contato. Uma batida fora do centro também gera rotação. Veículos civis e estacionados podem ser empurrados. Quatro zonas acumulam amassados. Rodas, portas e para-choques podem se soltar individualmente. A carroceria oscila com o impacto e perder uma roda reduz a aderência.
- **Água.** A simulação e o shader compartilham quatro ondas direcionais. Seis amostras do casco calculam empuxo e torque. A lancha ganha sustentação com velocidade e área em contato com a água. Carros avariados alagam e podem afundar. Objetos leves e ragdolls recebem empuxo. A água rasa desacelera a caminhada, e o jogador pode nadar e embarcar.
- **Objetos físicos.** Cones, caixotes, pneus, tambores e barreiras têm massas próprias, atrito, rotação e repouso. O carro do jogador recebe parte do impulso de volta ao bater neles. Objetos frágeis podem quebrar, e o volume deslocado determina se um objeto flutua.
- **Cidade e IA.** Até dez motoristas civis usam faixas, cruzamentos e semáforos. Os 56 pedestres reagem a acidentes e podem avisar a polícia quando testemunham uma infração. A busca pode chegar a cinco estrelas. As viaturas seguem a última posição conhecida, perseguem quando veem o jogador e podem prendê-lo se o cercarem com o veículo parado ou a pé.
- **Renderização.** PBR forward instanciado, três cascatas, frustum e LOD, render HDR com ACES, SSAO por profundidade, bloom, chuva e reflexão analítica do céu no piso molhado. HUD e ferramentas usam o renderizador da própria engine.
- **Áudio.** Síntese estéreo WinMM, RPM, pneus, impactos, passos diferenciados, chuva e sirene. Os veículos civis contribuem para uma camada de motores com posição, distância e Doppler aproximado. Buzinas e vidro quebrando têm efeitos próprios.

## Limitações desta entrega

| Área | O que ainda falta |
| --- | --- |
| Física geral | O solver se concentra nos personagens e na cidade atual. Não tem GJK/EPA, colisão com malha arbitrária, contato entre ragdolls ou um chassi simulado como corpo rígido de massa finita no mesmo solver. |
| Animação | A subida é procedural. Entradas comuns ainda são imediatas. Não há retargeting, clipes de recuperação distintos, IK no volante nem animação para arrancar motorista. Degraus são limitados à altura do meio-fio. Quedas normais não disparam ragdoll; um tiro te machuca e te faz recuar, mas não te derruba. |
| Veículos | A dinâmica planar combina pneus virtuais, suspensão vertical por roda e rolagem separada. Os impactos de objetos em veículos da IA têm resposta simplificada. |
| Água | A água usa uma superfície de ondas, empuxo aproximado por volume e reflexão do céu. |
| IA | Trânsito e patrulhas usam o grid de ruas e regras locais. A perseguição se concentra em viaturas e busca pela última posição conhecida. |
| Mundo e ferramentas | Setores são gerados no início; ainda não há streaming, occlusion culling, reflexos de prédios em tela ou importação de modelos. O painel é nativo, sem ImGui. A engine sincroniza jobs antes de renderizar; não há thread de simulação publicando snapshots simultaneamente ao render. |

## Benchmark

```powershell
.\benchmark.cmd 900 --hidden
```

Gera dez relatórios em `benchmarks\`. Use `--windowed` para ver a execução. O perfil Equilibrado usa 1920 × 1080, três cascatas de 1024² e pós-processamento ativo. VSync fica desligado. O **1% low** usa a média dos 1% de quadros mais lentos. O pico de memória residente mede o processo.

### Medição da rodada 4 da 1.6.1 na Radeon 680M (notebook na bateria)

900 quadros, 1920 × 1080, perfil Equilibrado, `--hidden`, **na bateria**. Para comparar, a build da rodada 3 (do `_backup-antes-v4`) foi medida no mesmo momento: **cidade 95,6 FPS** antes contra **94,0 / 94,5 FPS** agora, ou seja, florestas, montanhas e o personagem novo custaram ~1%. Na tomada a mesma cena tinha dado 150 FPS.

| Cena | FPS médio | 1% low | CPU simulação | CPU render | GPU + present |
| --- | ---: | ---: | ---: | ---: | ---: |
| Cidade | 94,0 | 58,1 | 0,83 ms | 1,34 ms | 8,46 ms |
| Desvirar | 93,6 | 74,2 | 0,58 ms | 1,22 ms | 8,88 ms |
| Ragdoll (3 atropelados) | 88,3 | 63,5 | 1,14 ms | 1,20 ms | 8,99 ms |
| Afundar | 110,7 | 72,8 | 0,41 ms | 0,93 ms | 7,70 ms |
| Afogar | 103,8 | 73,9 | 0,37 ms | 0,94 ms | 8,33 ms |
| Perseguição 3 estrelas | 93,5 | 63,4 | 0,78 ms | 1,28 ms | 8,63 ms |
| Floresta | 103,3 | 78,6 | 0,61 ms | 1,10 ms | 7,97 ms |
| Montanha | 97,2 | 66,8 | 0,66 ms | 1,24 ms | 8,39 ms |

Tempos de CPU por quadro (2 passos de simulação de 120 Hz por quadro). O jogo é limitado pela GPU.

### Medição da 1.6.1 (cidade-ilha) na Radeon 680M

900 quadros, 1920 × 1080, perfil Equilibrado, `--hidden`: **cidade 150,6 FPS** de média (1% low 118,6), rendição 147,8, tiroteio 149,8, bater na polícia 144,8, ilha (dirigindo para o mar) 175,4 (1% low 108,1) e curva 151,9. Pico de memória de ~191 MiB.

### Medição da 1.6.0 na Radeon 680M

Ryzen 7 7735HS, Windows, áudio ligado e janela oculta. Cada cenário mede 900 quadros depois de 120 de aquecimento. Esta tabela registra a versão antes do ajuste de condução.

| Cena | FPS médio | 1% low | Pior quadro | Pico residente |
| --- | ---: | ---: | ---: | ---: |
| Cidade com tráfego | 143,17 | 58,28 | 44,49 ms | 199,97 MiB |
| Perseguição | 141,60 | 85,49 | 36,61 ms | 162,96 MiB |
| Explosão com 12 ragdolls | 135,82 | 93,78 | 11,46 ms | 135,23 MiB |
| Capotamento e recuperação | 155,80 | 128,88 | 8,02 ms | 134,91 MiB |
| Ejeção e vidro | 143,07 | 120,26 | 8,53 ms | 135,22 MiB |
| Empurrão entre carros | 156,62 | 104,20 | 11,25 ms | 146,50 MiB |
| Mar | 188,85 | 110,65 | 17,83 ms | 161,88 MiB |
| Lago | 166,72 | 112,35 | 15,64 ms | 162,09 MiB |
| Laboratório de peso | 153,29 | 128,14 | 8,13 ms | 135,11 MiB |
| Lancha | 198,42 | 77,79 | 45,33 ms | 162,04 MiB |

Os 11 grupos do CTest passaram. O laboratório deslocou a barreira de 2.400 kg, a lancha atingiu 66,7 km/h no teste de aceleração e a perseguição registrou dois carros de polícia. O teste de física também cobre carga nos eixos, frenagem com carga, direção no molhado e natação após o ragdoll. A cidade ficou abaixo de 60 FPS no 1% low. As verificações de controle usaram entradas simuladas.

Para reproduzir um cenário, use `--scene weight`, `--scene boat`, `--scene pursuit` ou `--scene crash`. Com `--benchmark 900`, os comandos são automatizados. `--windowed`, `--width`, `--height`, `--shadow`, `--rain` e `--mute` alteram as condições do teste.

