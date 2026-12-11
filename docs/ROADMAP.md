# Roadmap, bugs e progresso

Documento vivo do projeto. Atualizar a cada sessão de trabalho: o que foi feito, o que falta,
bugs conhecidos e ideias de melhoria.

Legenda: ✅ feito · 🔄 em andamento · ⏳ pendente · 🐞 bug · 💡 ideia

---

## Visão geral da arquitetura

```
ROM do usuário (game/*.a26)
        │  validação MD5 (nenhum dado do jogo no repositório)
        ▼
Núcleo Atari 2600 próprio (MIT)  ── 6507 ciclo-a-ciclo + TIA + RIOT
        │  hooks por endereço de PC (sem alterar a ROM)
        ▼
Camada de jogo ── modos co-op, 2º jato nativo, placares separados   (fase 3)
        │
        ├─► Renderizador Original: saída fiel da TIA + filtros/CRT  (fase 1 ✅)
        └─► Renderizador HD: cena reconstruída da RAM, MSAA,
            interpolação, widescreen, texturas HD                   (fase 4)
```

O co-op simultâneo **não existe na ROM** (o modo de 2 jogadores original é alternado, e o kernel
da TIA só desenha um jato). Por isso ele é implementado como uma camada nativa por cima do jogo
original: a ROM continua simulando o rio, os inimigos e a rolagem, e o 2º jato é nosso, com
colisão feita por software contra as camadas de pixel da TIA (o núcleo já grava a máscara de
camadas PF/P0/P1/M0/BL por pixel para isso).

---

## Fase 1: Núcleo + launcher base ✅ (2026-12-10)

- ✅ CPU 6507: todos os opcodes oficiais, os ilegais comuns e decimal; temporização por acesso
  ao barramento (inclusive leituras fantasmas).
- ✅ TIA: playfield (repetido/refletido, score mode, prioridade), 2 players (NUSIZ, cópias,
  tamanhos, REFP, VDEL), mísseis, bola, HMOVE (com barras HMOVE), RESPx, 15 colisões,
  WSYNC/RDY, VSYNC/VBLANK, entradas INPT4/5 com latch.
- ✅ Áudio da TIA: 2 canais, polinômios de 4/5/9 bits, divisores.
- ✅ RIOT: 128 B de RAM, timer, SWCHA/SWCHB.
- ✅ ROM: validação MD5 (aceita 4K e dumps espelhados de 8/16K), busca automática em `game/`.
- ✅ Ferramenta `rr_headless` (testes sem janela, dump de PNG, mapa de camadas por linha).
- ✅ App SDL3 + OpenGL 3.3 + Dear ImGui:
  - ✅ janela, tela cheia sem bordas, tela cheia exclusiva (resolução e Hz), VSync
    desligado/ligado/adaptativo, limitador de FPS, contador de FPS;
  - ✅ filtros vizinho/bilinear nítido/bilinear, 4:3/pixel perfeito/esticar, escala inteira;
  - ✅ CRT: scanlines, curvatura, máscara de sombra, vinheta; brilho, contraste, saturação,
    gama; matiz e saturação da paleta; esconder barras HMOVE;
  - ✅ controles remapeáveis por jogador (teclado, mouse com botões e direção, controle), com
    escolha de controle por jogador, zona morta e sensibilidade do mouse;
  - ✅ save states (F5 salva, F8 carrega, F6/F7 trocam o slot), validados pelo MD5 da ROM;
  - ✅ screenshots (F12), avanço rápido (Tab), pausa (P), menu (Esc);
  - ✅ idioma inglês (padrão) e português (BR);
  - ✅ pastas `game/`, `mods/`, `texture/` e `save/` criadas ao lado do exe;
  - ✅ arrastar e soltar a ROM na janela, botão "Selecionar ROM...".
- ✅ `--smoke-test N` (abre, joga N segundos, tira print e fecha).

## Fase 2: Precisão e polimento 🔄

Feito em 2026-12-10 (retorno do primeiro teste):
- ✅ **Widescreen (preencher a tela)**, agora o padrão: estende as bordas do cenário (margens,
  estrada e barra de status) para qualquer proporção, sem distorcer o jogo. Os sprites nunca são
  "arrastados" para fora (a extensão usa a cor do cenário, pulando objetos).
- ✅ Recorte vertical exato (sem faixas pretas em cima e embaixo).
- ✅ **F1 abre o menu** de configurações (o Esc continua funcionando); **F3 = 1 jogador,
  F4 = 2 jogadores** (reinicia na hora, como o GAME SELECT); contador de FPS no **F10**.
- ✅ **Input lag:** run-ahead de 1 frame (configurável 0 a 2) e modo de baixa latência
  (`glFinish` após o swap: o driver não enfileira quadros com VSync).
- ✅ **Cursor no jogo:** fica escondido enquanto se joga (o backend do ImGui reexibia o cursor a
  cada frame; corrigido). Em tela cheia, o mouse fica preso na janela. O cursor volta ao abrir o
  menu (F1/Esc) e enquanto **Alt** estiver pressionado.
- ✅ Checkbox "Iniciar o jogo direto ao abrir o programa (pular o launcher)" na aba Jogo.
- ✅ A escolha de 1/2 jogadores agora fica salva no `riverraid.ini`.
- ✅ Migração automática do `riverraid.ini` antigo (`[meta] version = 2`).
- ✅ **Princípio do projeto:** a experiência original sempre fica disponível e toda melhoria é
  opcional. Presets na aba Graphics:
  - **Original (4:3)**: 4:3, pixels nítidos (vizinho mais próximo), barras HMOVE visíveis, sem
    efeitos;
  - **Moderno (Widescreen)**: preenche a tela, bilinear nítido, FXAA;
  - **CRT Retrô**: 4:3, scanlines, curvatura, máscara.
  Depois de aplicar um preset, cada opção continua ajustável à mão.
- ✅ **FXAA** disponível no renderizador Original (passe de pós-processamento com framebuffer
  intermediário).
- ✅ Limite de FPS em lista: ilimitado, 30, 60, 75, 120, 144, 165, 240 e 360 (vale com VSync
  desligado; com VSync ligado acompanha o monitor). Também há o campo **FPS personalizado**
  (qualquer valor de 1 a 1000; 0 = sem limite), salvo no `riverraid.ini`.
- Opções de vídeo disponíveis hoje: modo de tela (janela, sem bordas, exclusiva), resolução,
  taxa de atualização (Hz) na exclusiva, VSync (desligado, ligado, adaptativo), limite de FPS,
  mostrar FPS, filtro de textura (vizinho, bilinear nítido, bilinear), proporção (4:3, pixel
  perfeito, esticar, widescreen), escala inteira, anti-aliasing (FXAA), efeitos CRT, cor
  (brilho, contraste, saturação, gama, matiz e saturação da paleta), barras HMOVE, run-ahead e
  baixa latência.
- ⏳ MSAA, interpolação de quadros acima de 60 Hz e texturas HD dependem do renderizador HD
  (fase 4). As opções já aparecem desativadas no menu.

Pendente:

- ⏳ Testar a precisão da TIA em mais casos: comparar frames com o Stella (só como referência
  visual, sem usar código dele).
- ⏳ Calibrar a paleta NTSC com valores medidos (hoje ela é gerada por fórmula; o padrão atual é
  matiz −8° e saturação 0.40).
- ⏳ Validar o áudio de ouvido (motor do jato, tiro, explosão, ponte, alerta de combustível) e
  ajustar os modos AUDC 2/3/6/10/14/15.
- ⏳ Controle dinâmico de taxa mais fino: ajustar `SDL_SetAudioStreamFrequencyRatio` em vez de
  ±0,5% na velocidade do jogo.
- ⏳ Modo "sincronizar com o monitor" quando a taxa for ~60 Hz (1 frame do jogo por vsync).
- ⏳ Recordes por modo salvos em `save/highscores.json`.
- ⏳ Rebobinar (rewind) usando buffer circular de save states (o núcleo já é serializável).
- ⏳ Ícone do exe, informações de versão e fonte própria com licença OFL embutida (hoje usa a
  Segoe UI do sistema).
- ⏳ Navegação completa da UI pelo controle (o ImGui já tem navegação; falta testar).
- ⏳ CI no GitHub Actions (Windows + Linux) rodando o `rr_headless` sem ROM, ou só compilando.
- ✅ Pacote de release v1.0 (2026-12-10): `RiverRaidDefinitiveHDPC-v1.0-win64.zip` com o exe, as pastas
  `game/ mods/ texture/ save/`, `README.txt` bilíngue e `LICENSE.txt`. O exe é autossuficiente (SDL3 estático).
- ✅ Ícone do projeto (arte do autor): fundo transparente gerado por `tools/make_icon.py`; usado no README,
  no `.exe` (`assets/icon/RiverRaid.ico`), na janela e no topo do launcher.
- ✅ Log por sessão em `logs/riverraid_AAAA-MM-DD_HH-MM-SS.log` (versão, GPU, tela, MD5 da ROM, configurações,
  modo, controles conectados, save states, mensagens do SDL). Em caso de travamento grava a exceção e um
  `.dmp` com o mesmo nome e avisa o jogador. Guarda as 10 últimas sessões. O log não grava caminhos de pastas
  (para não expor o nome do usuário). Botão `logs/` na aba About. Teste: `--test-crash`.

## Fase 3: Co-op 🔄

### Feito (2026-12-10)
- ✅ **Menu de modos** sobre o jogo: painel preto com 50% de opacidade e o jogo rodando ao fundo.
  Opções: 1 Jogador, 2 Jogadores (alternado, original), 2 Jogadores Co-op: Equipe, 2 Jogadores
  Co-op: Rivais, Configurações e Voltar ao Launcher. Navega com WASD/setas/controle e confirma
  com Espaço/Enter/A (o mouse também funciona). Escolher um modo reinicia o jogo nele.
  - Abre ao iniciar o jogo (opção "Mostrar o menu de modos ao iniciar" na aba Jogo) e pelo
    botão **Trocar Modo** no menu de pausa. A aba Jogo tem o mesmo seletor; F3/F4 continuam
    valendo.
- ✅ **Co-op simultâneo nativo** (`src/app/coop.*`), em cima da ROM sem modificá-la:
  - P1 pilota o jato da ROM; o jato do P2 é simulado pelo launcher e desenhado por cima do frame.
    O sprite é copiado do jato que a própria ROM do usuário desenha (nenhum gráfico no repositório),
    em rosa. A explosão é um efeito procedural próprio.
  - Na decolagem, os jatos ficam **lado a lado e simétricos** em relação ao centro do rio (o
    launcher reposiciona o jato da ROM), como no print de referência. O P2 é **verde fluorescente**.
    Se o P2 morre sozinho, renasce ao lado do P1, pisca e fica invulnerável por 2 s.
  - O sprite do P2 é capturado da ROM só na área de jogo (a barra de status também usa o mesmo
    objeto), sempre guardando a forma completa (durante a rolagem inicial o jato aparece cortado).
  - O seletor de modo saiu do launcher: o modo é escolhido só no menu dentro do jogo (ou F3/F4).
  - Colisões do P2 por software, usando a máscara de camadas por pixel: margem (PF) = morte;
    inimigo/ponte = morte e o inimigo explode; tanque de combustível = reabastece (mesma taxa da
    ROM, com o som original).
  - Tiro do P2: o acerto é injetado no byte de acerto da ROM (`$E2`) no ponto em que a ROM o lê
    (`$F6B3`). Assim, explosão, som e pontuação são os originais, e os pontos vão para quem acertou.
  - Velocidade compartilhada: qualquer um acelera; só desacelera se ninguém estiver acelerando.
  - **A fase só reinicia quando os dois morrem.** Se o jogador que pilota o jato da ROM bate
    (margem, inimigo ou ponte) enquanto o outro está vivo (já renasceu), os papéis trocam: o
    sobrevivente assume o jato da ROM, na posição onde estava voando, e o que bateu vira o jato
    simulado, explodindo no lugar da batida e renascendo 2,5 s depois. Quem pilota o jato da ROM
    aparece na própria cor (o P2 continua verde). Ganchos usados: `$F5F3` (leitura de
    `collidedEnemy`), `$F62D` (leitura de `PFCrashFlag`) e `$F5AB` (decremento de vidas quando um
    jato novo entra). Combustível zerado continua derrubando os dois (o tanque é compartilhado).
  - Combustível compartilhado (o da ROM). Cada jogador tem vidas próprias (3 de reserva); a ROM
    mostra as vidas de quem pilota o jato dela. Game over só quando os dois ficam sem vidas.
  - Teste determinístico `rr_cooptest <rom> --script P:F0-F1:TECLAS` (com piloto automático `A`):
    verificado P1 bate → P2 assume sem reiniciar; P1 renasce; P2 bate → P1 assume de novo; o P2
    morrer sozinho não reinicia; os dois mortos → a fase reinicia.
  - **Equipe**: a cada 10.000 pontos do time, o P2 ganha uma vida (o P1 já ganha pela ROM).
    **Rivais**: o P2 ganha vida a cada 10.000 dos próprios pontos.
  - HUD nos cantos inferiores: placar e vidas de cada jogador.
  - Compatível com run-ahead (o estado do co-op volta junto no rollback) e com save state (o P2
    reentra protegido depois do F8).
- ✅ Teclado: P1 = WASD + Espaço (ou mouse), P2 = setas + Ctrl direito (ou numpad). Fora do co-op
  os dois conjuntos controlam o jato. Cada jogador escolhe o seu controle na aba Controles, com
  aviso quando os dois usam o mesmo. O `riverraid.ini` migra para a versão 3, e os comandos de
  jogador voltam ao novo padrão.
- ✅ Testes automáticos: `--smoke-test N --mode M --bot-p2` (um "robô" pilota o P2). No teste, o P2
  marcou pontos que foram atribuídos a ele, e o placar do time bateu com o da ROM.

### Pendente
- ⏳ Medidor de combustível separado por jogador (como no print de referência), se quisermos o modo
  "Rivais" mais fiel.
- ⏳ O jato do P2 não inclina ao virar (usa só o sprite reto).
- ⏳ Míssil do P2 em linha reta (o da ROM é guiado na dificuldade B).
- ⏳ Modo Escolta (1 jogador): definir as regras.
- ⏳ O save state não grava o estado do P2 (placar e vidas do P2 voltam aos do momento do F8 só
  em parte).

### Plano original

Modos inspirados no print de referência (2 jatos lado a lado, 2 medidores de combustível, vidas
separadas):

- ⏳ **2 Player Joint**: 2 jatos ao mesmo tempo, vidas compartilhadas, combustível individual.
- ⏳ **2 Player Own It**: cada jogador com o seu combustível, vidas e placar.
- ⏳ **1 Player Escort**: jogador + ala controlado pela IA.
- Referência de controles (no remake `riverridepcmulti`, menu → "2 Player Joint"): **um jogador usa
  WASD e o outro as setas**. Nos modos co-op, o padrão do teclado será P1 = WASD + Espaço e
  P2 = setas + Ctrl/Enter (hoje WASD e setas são os dois atalhos do jogador 1). Tudo continua
  remapeável.
- Plano técnico:
  1. ⏳ Mapear na ROM os endereços dos pontos de hook: fim do kernel (antes da lógica ler
     `hitEnemyIdx`/`collidedEnemy`), cálculo de combustível, morte e respawn.
  2. ⏳ 2º jato nativo: posição X, velocidade, míssil, combustível e vidas próprios. É desenhado
     por cima do frame da TIA (sprite do jato lido da ROM em tempo de execução).
  3. ⏳ Colisões do 2º jato por software, usando a máscara de camadas por pixel
     (`Tia::frameLayers`): margens (PF), inimigos (P1), tanque de combustível (P1 com id FUEL).
  4. ⏳ Míssil do jato 2 acertando inimigo: injetar o índice do bloco em `hitEnemyIdx` ($E2)
     para que a ROM execute a explosão e a pontuação originais. Atribuir os pontos ao jogador
     certo pela diferença do placar.
  5. ⏳ Velocidade de rolagem compartilhada: regra configurável (líder, média, o mais lento).
  6. ⏳ HUD duplo (2 medidores de combustível, 2 contadores de vidas) desenhado pelo launcher.
  7. ⏳ Save states incluindo o estado da camada co-op.
- 💡 Co-op online (rollback) no futuro: o núcleo é determinístico e serializável.

### Análise do remake (REA/Ghidra, 2026-12-10)

O `River_Raid.exe` do remake é GameMaker: Studio 1.x compilado com YYC: a lógica é x86 nativa e
os nomes dos scripts ficam numa tabela (nome → função). Para a análise foram decompilados
`CreatePlayerJet`, `DestroyPlayerJet` e `ScoreHit`. Abaixo estão só as **regras de jogo**, em
palavras nossas. Nenhum código ou asset do remake entra no repositório.

- Cada jato é uma instância própria com placar e vidas próprios. O HUD mostra os dois.
- Os pontos por alvo são os mesmos do Atari (navio 30, helicóptero 60, combustível 80, jato 100,
  ponte 500). Existe um caso de ponte valendo 250, provavelmente quando os dois jogadores atingem
  a ponte ao mesmo tempo ou em um dos modos.
- Vida extra a cada 10.000 pontos: o remake compara `pontos/10000` antes e depois do acerto. Em
  um modo (Joint), os **dois** jogadores ganham a vida; no outro, só quem marcou.
- O placar trava em 999.999.
- Quando um jato é destruído, o remake toca um entre três sons de explosão e, em certas
  condições, destrói também o jato parceiro (modo em que os dois dependem um do outro).
- A ROM do Atari guarda o acerto do míssil em `hitEnemyIdx` ($E2). A lógica pós-kernel lê esse
  valor, troca a forma do objeto por explosão e soma os pontos (com a vida extra a cada 10.000
  pelo ponteiro de vidas). É o ponto de injeção do míssil do jato 2.

Decisões para a nossa implementação:
- **Joint**: 2 jatos, rolagem compartilhada (sobe se qualquer um acelera; desacelera se algum
  freia e ninguém acelera), combustível compartilhado (é o da ROM), placares separados, vidas
  separadas, vida extra para os dois a cada 10.000 pontos do time.
- **Own It**: igual, mas a vida extra vai só para quem marcou.
- **Escort**: a confirmar (o objeto `objVIP` sugere escoltar um alvo, não um ala da IA).

## Fase 4: Renderizador HD ⏳

- ⏳ Reconstruir a cena a partir da RAM (`blockLst`, `XPos1Lst`, `State1Lst`, `Shape1IdLst`,
  `PF1Lst`/`PF2Lst`, `blockOffset`, `playerX`) e desenhar em resolução nativa.
- ⏳ MSAA 2/4/8x, FXAA; interpolação de posições entre os ticks de 60 Hz para 120/144/240 Hz.
- ⏳ Widescreen: estender as margens verdes para 16:9/21:9 sem distorcer.
- ⏳ Pacotes de textura HD em `texture/<pack>/pack.json` (substituição por id de forma: jato,
  helicóptero, navio, avião, ponte, casa, combustível, explosões e dígitos).
- ⏳ HUD em alta resolução.

## Fase 5: Mods ⏳

- ⏳ `mods/<mod>/mod.json` com: patches de RAM/ROM aplicados em memória (nunca no disco),
  hooks de dificuldade, ponte inicial, semente aleatória e paleta.
- 💡 Scripts Lua opcionais.
- 💡 Opção de começar em qualquer ponte (gravando o nível e as sementes do gerador).

---

## Bugs conhecidos 🐞

| # | Descrição | Gravidade | Status |
|---|---|---|---|
| 1 | Paleta gerada por fórmula; tons podem diferir um pouco de uma TV/Stella | baixa | aberto |
| 2 | RESPx no meio da linha desenha a cópia principal na mesma linha (no hardware ela só aparece na linha seguinte) | baixa (River Raid não depende disso) | aberto |
| 3 | Efeitos de HMOVE tardio e escrita em HMxx durante o HMOVE não são emulados | baixa | aberto |
| 4 | Atraso de escrita no playfield (granularidade de 4 pixels) não é emulado | baixa | aberto |
| 5 | Áudio ainda não validado de ouvido (modos AUDC aproximados) | média | aberto |
| 6 | A tela do launcher ainda não foi conferida visualmente pelo teste automático (só o jogo) | baixa | aberto |
| 7 | Tela cheia exclusiva ainda não testada em vários monitores/taxas | média | aberto |
| 8 | ROM PAL não reconhecida (só o MD5 NTSC está cadastrado) | baixa | aberto |
| 9 | `Start at bridge 5` existe no config, mas não tem implementação (a ROM só tem variação 1P/2P) | baixa | aberto |

Corrigidos:
- ✅ F11 deixava barras pretas laterais e em cima/embaixo (agora Widescreen + recorte exato).
- ✅ Input lag perceptível (run-ahead + baixa latência).
- ✅ WSYNC escrito exatamente no fim da linha perdia uma linha inteira (placar com glifos "∩").
- ✅ Matiz da paleta deixava o rio roxo.

---

## Registro de sessões

### 2026-12-11
- Regras dos modos alinhadas com o design do autor:
  - **Equipe**: tudo compartilhado menos as vidas. O HUD mostra só as vidas de cada jogador; o placar é
    o do topo (o da ROM).
  - **Rivais**: um contra o outro, pontos separados; vence quem chegar mais longe com vida. Distância
    por jogador = soma da velocidade de rolagem (`$B5`) por quadro enquanto ele está voando. HUD com
    placar, vidas e distância; no game over aparece o vencedor (empate na distância: maior placar).
  - Dicas do menu de modos reescritas (EN/PT). README atualizado com os três modos.
- ✅ Ambiente reinstalado (Git, VS Build Tools 2026) e projeto compilado.
- ✅ **Jato simulado igual ao original**, medido quadro a quadro com `rr_cooptest --trace`:
  - movimento lateral: no 1º quadro anda 1 px, depois a velocidade sobe 8/256 px por quadro até
    1 px/quadro (`$B3` = X, `$B4` = fração); ao soltar, para na hora e zera a fração;
  - inclinação: o quadro mostra a forma do comando do quadro anterior (reto, inclinado à direita
    ou o espelho para a esquerda), com deslocamento de +1 px;
  - **bug corrigido:** a forma inclinada (14 linhas) era guardada como a reta (13 linhas) porque a
    captura ficava com a mais alta. Agora a reta só é aceita se for simétrica, e cada forma tem o
    seu lugar.
- ✅ **Rivais com combustível separado:** o tanque da ROM é de quem pilota o jato da ROM; o outro
  gasta a mesma taxa medida da ROM (0x20 por quadro). Se o piloto da ROM vai ficar sem combustível
  e o outro está voando, os papéis trocam (como numa batida) e o sobrevivente leva o próprio
  combustível. A ROM mata o jato quando o tanque fica abaixo de 0x20.
- ✅ **Barra de status própria no Rivais** (desenhada no quadro, fonte e ícones próprios): P1 à
  esquerda e P2 à direita com placar, medidor de combustível e vidas; distância no meio.
- ✅ **Barra própria também na Equipe**: placar, combustível e distância do time no meio
  (compartilhados; a distância conta enquanto qualquer um estiver voando), vidas
  do P1 à esquerda e do P2 à direita. As caixas de vidas do ImGui nos cantos saíram.
- ✅ **Barra nova também no 1 Jogador** (placar, combustível e distância no meio, vidas à esquerda,
  lidas do ponteiro de vidas `$C0`). O modo 2 Jogadores alternado continua com a barra original.
- ✅ Opção **Gráficos > Barra de status clássica** (`classic_status_bar` no ini): volta a barra do
  jogo original em todos os modos; no co-op as informações de cada jogador vão para caixas nos
  cantos. O preset Original liga a opção e o Moderno desliga.
- ✅ Padrão do sistema = preset **Moderno** (o FXAA agora vem ligado). Versão **1.1**; pacote
  `RiverRaidDefinitiveHDPC-v1.1-win64.zip`.
- `rr_cooptest`: novas opções `--rivals`, `--trace F0-F1`, `--pin-x` e `--poke F:END:VAL`.

### 2026-12-10
- Análise: a ROM do usuário é o 4K NTSC padrão espelhado 4x. O "River Raid PC multi" é um
  remake em GameMaker: Studio 1.x compilado com YYC (sem chunk CODE no `data.win`); a lógica
  está em x86 nativo e pode ser estudada com o REA/Ghidra (88 funções `gml_*`).
- Implementada a fase 1 completa. O jogo roda corretamente e o placar, o combustível, a ponte,
  os inimigos e o míssil foram validados por dumps de frames.
- Decisões: núcleo próprio em MIT (sem código GPL); co-op como camada nativa sobre a ROM;
  repositório separado em `RiverRideCodigo/`.
- Retorno do usuário no 1º teste: barras pretas no F11, F1 deveria abrir o menu, F3/F4 para
  1/2 jogadores, input lag, opção de iniciar direto e configurações persistentes. Tudo
  implementado e validado: widescreen testado numa janela 1600×900 e migração do ini
  conferida.
