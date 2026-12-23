# Roadmap

🌐 [English](ROADMAP.md) · **Português (BR)**

Estado do port nativo de Heavenly Sword (`BCUS98132`, disco v01.00) para
macOS/arm64 (com builds experimentais para Windows e Android) e o que vem
a seguir. `[x]` = feito e conferido; `[ ]` = a fazer.

## Visão geral (2026-12-23)

- **Roda:** boot, logos, a instalação dos dados do jogo, a tela de título, o
  menu principal e o vídeo de apresentação dele, o prólogo inteiro
  (cinemática de abertura, primeira batalha, o carregamento do ch0, o
  purgatório), a volta ao menu com CHAPTER SELECT liberado e a batalha do
  forte do capítulo 1. Com som o tempo todo. Capturas no [README](README.pt-BR.md).
- **Velocidade:** 59,73–59,78 fps de média em 210 s em probes limpas do
  pátio, nenhum quadro acima de 33 ms (menus e FMV nos 30 do jogo). Os 60
  sustentados na luta mais pesada ainda precisam ser confirmados
  ([protocolo](docs/performance.md)).
- **O travamento no meio da batalha:** achado e corrigido em 2026-12-02
  (abaixo): 2 em 20 execuções da batalha do forte antes, nenhum em 42
  depois.
- **App:** o launcher (do port do Afro Samurai) e uma entrada no
  RecompLauncher chegaram em 2026-11-30; a primeira release, v0.1.0, em
  2026-12-01.
- **Outras plataformas:** o Windows compila a partir do código e roda
  (experimental, 23–28 fps em 1440p na batalha do prólogo); o Android está
  em andamento num tablet Snapdragon 8s Gen 4 (21–22 fps na luta do
  capítulo 1 em 720p, meta de 30 estáveis). Detalhes em
  [Outras plataformas](#outras-plataformas).
- **Ainda não:** o capítulo 1 jogado até o fim, o resto da história, uma
  sessão inteira com controle, 30 estáveis no Windows e no Android, Linux.

---

## O que falta para ficar 100% jogável

### Bloqueios

- [x] **O travamento no meio da batalha** (2026-12-02). A imagem parava
      enquanto o som continuava: a thread principal da PPU dormia no
      semáforo de "PPU ociosa" do gerenciador de jobs esperando uma conclusão
      que nunca chegava, porque uma task do Havok (`spu_0000`) esperava para
      sempre por um slot livre de buffer de job.
  - A causa: o alocador de slots (`0x1A2DC`) manda um único pedido à thread
    da PPU que repõe os slots quando o bitmap está vazio, e depois só espera
    o bitmap mudar. Quando outras tasks pegavam essa reposição primeiro,
    quem pediu acordava com o bitmap vazio e o seu único pedido já gasto.
    Dois travamentos pegos só com contadores (`PS3_EVTQ_RING=watch`)
    mostraram isso: todo "acorda" enviado pela SPU tinha sido recebido, a
    thread de reposição dormia sem nada pendente e a task esperava num
    bitmap sem slot livre e sem reposição a caminho. O bitmap não vaza: no
    jogo normal a contagem de slots livres oscila de 0 a 13.
  - A correção (`tools/spu_patches.py`, aplicada ao código traduzido depois
    da tradução das SPUs) pede de novo quando a task acorda com esse bitmap
    vazio e o pedido dela de fato se perdeu: nada pendente na fila de
    reposição, a thread de reposição dormindo nela e a palavra de slots
    ainda zerada (`spurs_port_request_lost` no toolkit). `HS_SLOT_REREQ=0`
    a desliga. Além desses pedidos, a fila só leva a mensagem da PPU que
    encerra a thread de reposição numa troca de fase.
  - A primeira versão (2026-12-02) pedia de novo no máximo a cada 2 ms em
    qualquer despertar vazio, sem verificar. Custava cerca de 0,7 fps na
    batalha do forte, e os pedidos a mais encontraram a fila cheia 142 vezes
    em 30 execuções. A versão com verificação (2026-12-03) pede de novo de
    2 a 19 vezes por execução de 540 s e custa cerca de 0,45 fps
    (59,23/59,24/59,47 contra 59,69/59,94/59,78 em três pares, 300–510 s).
    A espera em BUSY soma 113 ms por execução, então a diferença não vem
    da verificação; parte dela pode ser que as execuções sem a correção que
    chegam ao fim são as em que a corrida não aconteceu.
  - Sem a correção, a task presa não dorme: acorda a cada escrita na linha
    e girou umas 420 mil vezes por segundo depois que a imagem parou (um
    build só de observação, 2026-12-03).
  - Probes de sete minutos na batalha do forte: 2 travamentos em 20
    execuções antes, 0 em 42 com a primeira versão e 0 em 30 com a
    verificada. Isso descarta a frequência antiga, não uma muito mais rara;
    o próximo teste é uma sessão longa jogada.
- [ ] **Jogar o capítulo 1 até o fim** e validar os checkpoints, as
      transições e os reinícios do áudio além das probes da batalha do
      forte.
- [ ] **O resto da história:** os capítulos não trazem módulos SPU próprios.
      Os 465 WADs do disco (57.492 entradas, 11,5 GB descomprimidos,
      2026-12-02) não têm nenhum ELF de SPU, nenhum módulo de job
      `0xC0DEC0DE` e nenhum ELF ou SELF de PPU; a mesma busca no EBOOT acha
      as 3 imagens e os 12 módulos já traduzidos. Nesses módulos, todo
      endereço de código carregado por um `ila` ou guardado numa tabela de
      ponteiros tem entrada traduzida; umas 200 rotinas que nada encontrado
      nomeia (umas 160 em dois módulos de job) não têm. Falta: saber se um
      capítulo seguinte alcança alguma delas, o que exige jogar os capítulos
      (o `SPU_INTERP_STATS` mostra); traduzi-las conforme aparecerem.

### Estabilidade

- [x] Dois vazamentos de memória na batalha (2026-12-02): a trava e a
      variável de condição de cada task SPU de vida curta, e descritores de
      textura do Metal sem um pool de autorelease que esvazie. Crescimento do
      heap em 380 s da batalha do forte: 68,6 MB antes, nenhum depois.
- [x] Engasgos curtos relatados em combate manual no forte. Rodar a mesma
      cena sozinha, sem frame dumps, e olhar os piores intervalos de
      apresentação com `tools/frametimes.py --worst 10 --stall-ms 50`; o
      relato original coincidiu com uma probe automática e usou leitura da
      GPU, então não isola a causa. Sem janela (2026-12-03): execuções sem a
      correção do travamento não têm nenhuma apresentação acima de 33 ms em
      300–510 s, e o cache de shaders foi descartado; com a correção, cada
      execução mostra uma rajada de cerca de um segundo de quadros de
      60–490 ms que não coincide com nenhum pedido refeito. Em tela cheia
      (2026-12-08), com as configurações do jogador (auto 2,25, SMAA,
      anisotrópico 16, nitidez 0,6) em 300–510 s: nenhum intervalo de
      apresentação igual ou acima de 50 ms, o pior 47 ms em vert+ e 41 ms
      em 16:9. O fim pesado da batalha roda a ~53 fps ali dos dois jeitos
      (53,66 vert+, 53,13 16:9), então o vert+ não custa nada mensurável; x1
      segura 60.
- [x] Uma probe de New Game que chega sozinha ao capítulo 1 (2026-12-04):
      `PAD_SCRIPT="$(tools/ch1_pad_script.py)"`. O New Game passa o filme de
      abertura e a batalha do prólogo antes do menu com CHAPTER SELECT, e esse
      menu chegou por volta de 270 s numa rodada e depois de 295 s na outra;
      por isso os apertos em horário fixo (62–116 s) caíam no prólogo e a
      probe antiga `ch1fps` ficou no menu de 300 s em diante. O script aperta
      CROSS a cada 5 s de 250 a 400 s, o que pega o padrão em cada passo (o
      menu, a roda de capítulos já em CHAPTER ONE) e pula as cenas. Na
      `ch1nav2` os dumps mostram a luta de abertura do capítulo 1 ("The Art
      of Battle", com HUD) de 410 s até o fim, aos 600 s.

### Gráficos

- [ ] Conferir neste jogo, numa janela, os recursos de imagem do toolkit:
      resolução interna, upscaling MetalFX, FXAA e SMAA, nitidez, filtro
      anisotrópico, os filtros de cor e a geração de quadros. Feito em tela
      cheia na batalha do forte (2026-12-07): resolução interna de x1 a x4
      e auto, SMAA, nitidez e anisotrópico 16, imagem e fps (veja Gráficos e
      resolução, abaixo). 2026-12-08, em tela cheia com captura real da
      tela: FXAA limpo; os filtros de cor (`PS3_LUT_PRESET=film`, vibrance,
      contraste, vinheta) aplicados como pedido a 59,92 fps; o MetalFX
      amplia (1280x804 -> 3022x1898), mas as duas capturas ficaram cobertas
      por outra janela, então falta ver a imagem dele. A geração de quadros
      ainda não roda neste jogo:
  - Ela só existe no caminho antigo de apresentação; a thread de
    apresentação, padrão neste port (`PS3RECOMP_RSX_PRESENT_THREAD=1`), a
    pula sem aviso.
  - A votação da câmera do toolkit não achou uma view-projection comum: o
    Heavenly Sword manda uma matriz já multiplicada por objeto (a posição
    sai de `c[268..271]` em 74 programas e de `c[280..283]` em 26, e
    nenhuma dá uma câmera por quadro: campos de visão de 166 e 1 grau). Os
    viewports dele mapeiam a profundidade do jeito do OpenGL (escala e
    deslocamento 0,5), que a votação agora aceita, e
    `PS3_FRAMEGEN_VOTE_MIN_W` tira dela o atlas de sombras de 1024x3072,
    que vencia a cena.
  - Próximo: a câmera tirada do próprio jogo (a projeção é montada em
    `func_00A426E0`, veja vert+) entregue com
    `rsx_draw_engine_framegen_camera`, e a interpolação levada para a
    thread de apresentação.
- [ ] Comparar algumas cenas com uma captura de referência (RPCS3 ou o
      console) para achar efeitos faltando.

### Saves

- [x] O jogo grava e carrega o autosave (`BCUS98132-GAMEAUTOSAVE`), que as
      probes usam para começar sempre do mesmo ponto.
- [ ] Conferir salvar e carregar nos checkpoints de cada capítulo.

### Controles

- [x] Teclado e mouse: um layout para jogo de luta corpo a corpo (WASD,
      câmera no mouse, J/I/K/L para os botões de ação, Q/E para as posturas),
      remapeável.
- [ ] Uma sessão inteira com controle (DualSense, DualShock 4, Xbox):
      botões, vibração, as posturas, os trechos com Sixaxis.

### Recompilação

- [x] Um comando a partir do disco (`tools/install.sh`), que continua de onde
      parou depois de uma falha; as etapas uma a uma com o `tools/rebuild.sh`.
- [ ] Uma recompilação limpa num segundo Mac, a partir de um clone novo, para
      provar que o processo não depende do estado desta máquina.

## Depois de jogável (melhorias)

### Gráficos e resolução

- [x] Resolução interna de x1 a x4 que mantém a imagem (2026-12-07).
  - Em `PS3_RES_SCALE=1.5` a batalha do forte ficava quase preta: a cadeia
    de luminância do jogo (64x64 dividida pela metade até o 1x1 de onde a
    PPU lê a exposição) para de dividir numa escala que não é inteira, e a
    exposição saía ~10x escura demais (luminância média 5-10 contra 76-80
    em 1 e 2). `PS3_RES_SCALE_SMALL=native`, ligado por padrão, mantém os
    alvos de até metade da tela no tamanho do console; 1.5 agora fica
    igual a 1.
  - `PS3_RES_SCALE_BIG=fit`, ligado por padrão: a cena de 2560x1440 do jogo
    (o supersample 2x2 dele mesmo sobre 720p) só cresce até a tela
    escalada, e não pela escala inteira. Em 3 o tempo de GPU da cena por
    quadro caiu de 24,3 para ~12 ms; perde-se o supersample além da tela.
  - Com SMAA ou FXAA e uma imagem maior que o seu lugar na tela, o
    anti-aliasing agora roda depois da redução Lanczos, no tamanho da tela:
    x3 em tela cheia com SMAA foi de 42 para 50 fps.
  - Batalha do forte em tela cheia, SMAA, aniso 16, nitidez 0,6: x1 59,9
    fps, x2 59,9, auto (2,25 num painel 3024x1964) 59,9, x3 cerca de 51
    (200-300 s; 37-40 no trecho mais pesado, 300-510 s), x4 48,7. x3 e x4
    são segurados pela thread principal do jogo, não pela GPU (veja
    Desempenho). Numa tela menor que 4K, o auto já usa todos os pixels.
- [x] Telas mais altas (16:10 e os painéis do MacBook), vert+ (2026-12-08).
  - Tela cheia e borderless pegam o formato da tela por padrão
    (`PS3_ASPECT=auto`, também quando não definido, resolvido no
    `hs_defaults()`); janela e execução headless ficam em 16:9. Num painel
    3024x1964 as faixas pretas em cima e embaixo sumiram. A tela cheia do
    macOS põe a janela abaixo do notch, então o auto usa a área segura da
    tela (3024x1900 aqui, uma imagem de 1280x804); borderless usa a tela
    inteira.
  - Abaixo de 16:9 todo alvo do motor fica `(16/9) / proporção` vezes mais
    alto (1280x831 a 3024:1964) e o HUD fica em 16:9 no meio, com o
    retângulo começando num pixel inteiro (um começo fracionário, 55,66,
    deixava uma linha preta atravessando a imagem). Quadros só de overlay
    ganham faixas em cima e embaixo.
  - A metade do jogo: só a proporção em `ctx+0xD0` espremeria a largura de
    16:9 na tela mais estreita, então a projeção (`func_00A426E0`) e o
    frustum de recorte (`func_00A5948C`) também recebem a tangente do
    meio-ângulo vertical dividida por k (mais dois ganchos em
    `tools/hs_aspect_hook.py`, depois do `tanf` de cada um, só para a
    proporção da vista principal): a largura de 16:9, mais altura.
  - Batalha do forte headless a 3024:1964: a imagem ocupa a altura, nada
    esticado, o HUD onde fica em 16:9; 21:9 conferido de novo, igual a
    antes. Ainda não medido: o custo em fps dos ~15% a mais de pixels, uma
    sessão inteira em janela.
  - Falta: os testes de "está na tela" mantêm a altura de 16:9, então algo
    bem na borda de cima ou de baixo pode contar como fora da tela (nada
    visto no forte); o véu do menu de pausa fica em 16:9. O Nativo do
    launcher agora quer dizer o formato da tela em tela cheia.
- [ ] Ultrawide (21:9 / 32:9), `PS3_ASPECT` (2026-12-04, até agora sem
      janela).
  - A metade do toolkit veio do fork do inFAMOUS 1: todo alvo do motor fica
    `proporção / (16/9)` vezes mais largo (1680x720 a 21:9), viewports,
    scissors, WPOS e os amostradores de leitura escalam x e y separados, e a
    apresentação mostra a imagem larga. Os desenhos depois da composição
    final do jogo no buffer da tela (FP `ac2a6b7cf0fa8b68`, achado com
    `PS3RECOMP_ENG_HUDLOG`; o port define `PS3_ASPECT_HUD_AFTER`) são o HUD
    e ficam em 16:9 no meio.
  - A metade do jogo é hor+ (o campo de visão vertical mantido). A projeção
    da vista principal tira a proporção do alvo de renderização, largura
    sobre altura, na `func_00732378` (`0x0073241C`); um gancho na tradução
    (`tools/hs_aspect_hook.py`, preso com o `lift_hooks.py` do toolkit)
    alarga esse quociente quando ele é 16:9. O frustum de descarte e as
    constantes de shader vêm do mesmo valor. Os testes de "está na tela"
    calculam `x * 16 / 9 * y` com um 16,0 cada, de um slot próprio da TOC;
    o `port/aspect.cpp` grava `9 * proporção` em cinco deles e a proporção
    no único lugar em que ela vem pronta, depois de conferir os bytes de
    cada slot. Os três slots de enquadramento da câmera ficam em 16,0.
  - Batalha do forte a 21:9, sem janela: mais dos dois lados na mesma
    altura, nada esticado, o HUD redondo e onde fica em 16:9. No menu de
    pausa o fundo 3D se alarga e o menu fica em 16:9, mas o véu escuro dele
    também, então as laterais ficam mais claras que o meio.
  - Custo em fps: nenhum que dê para medir neste Mac. Batalha do forte, o
    save de benchmark, ftrace de 300 a 510 s, os dois alternados: 16:9 a
    57,76 e 58,87 fps (63 e 65 quadros acima de 25 ms), 21:9 a 58,91 e
    59,79 (22 e 8). Cada rodada saiu mais rápida que a anterior, então
    leia 21:9 como empatado com 16:9 aqui, não mais rápido. A batalha
    roda perto do teto de 59,94 Hz, então os 31% de pixels a mais não
    apareceram; uma GPU mais lenta pode sentir.
  - O launcher tem a opção (Nativo, 21:9, 32:9; experimental).
  - Falta: uma sessão em janela e 32:9.
- [ ] Ícones de botão que acompanham o controle (Xbox, teclado), como nos
      ports do Afro Samurai e do inFAMOUS 2; precisa achar as texturas dos
      avisos deste jogo.
- [ ] HDR (EDR) e upscaling temporal: não começados; os temporais precisam
      de vetores de movimento.

### App para instalar e jogar (launcher)

- [x] O app de desktop, a partir do launcher do port do Afro Samurai:
      instalar a partir do disco, recompilar, jogar, ajustes de gráficos /
      desempenho / jogo / controles, gerenciador de saves, modo debug e
      visualizador de log, o ícone do disco, atalho Jogar, Adicionar à Steam
      (2026-11-30).
- [x] RecompLauncher: `recomplauncher.json`, o `--prepare` / `--play` sem
      janela, um zip para a listagem (2026-11-30).
- [x] A primeira release, v0.1.0 (`.dmg` e o zip do RecompLauncher): o
      bundle inteiro assinado ad hoc e conferido com `codesign --verify
      --deep --strict`, nenhum caminho da pasta pessoal em nenhum arquivo, e
      uma cópia em quarentena aberta como um download: o macOS pede uma vez
      para liberar um app não notarizado, não diz que está danificado
      (2026-12-01).
- [ ] Notarização (precisa de um Developer ID), para a primeira abertura não
      perguntar nada.
- [x] Atualização automática, como no app do inFAMOUS 2 (v0.1.1,
      2026-12-01): cada release traz um `.app.tar.gz` assinado com a chave
      minisign do projeto e o `latest.json`; o app confere a assinatura e a
      versão antes de se trocar no lugar. A primeira atualização instalada
      assim é a que vier depois da v0.1.1.
- [ ] Um teste em janela de todas as páginas do app com este jogo. Feito
      num navegador por enquanto (2026-12-01): todas as páginas e abas do
      Avançado, em EN e pt-BR, renderizadas a partir do front-end compilado
      com o `scripts/ui-mock.js` no Chrome sem janela; corrigiu um aviso de
      "recompile" que se repetia nas linhas de opção a cada atualização de
      status e três textos herdados do app do Afro Samurai (o layout dos
      controles, a geração de quadros a 30, os fps do skinning). Falta: o
      app de verdade, clicado numa janela.

### Desempenho

- [x] 60 fps renderizados sustentados na luta mais pesada do pátio
      (2026-12-08, x1): 59,94 fps em 300–510 s, o pior intervalo 21,3 ms e
      nenhum ≥25 ms, no protocolo do mesmo save com todos os padrões
      atuais; uma repetição com capturas esparsas mostrou a batalha na tela
      durante toda a janela ([docs/performance.md](docs/performance.md)).
      As execuções limpas anteriores tinham chegado a 59,73–59,78, com
      quatro a cinco intervalos ≥25 ms.
- [ ] As esperas ativas da thread principal nos contadores das lanes do WWS
      (`func_00CAE0E8` / `func_00CADCC8`, cerca de 10% do tempo dela):
      acordar as lanes de job mais cedo em vez de girar. Um primeiro passo
      está ligado por padrão (2026-12-07): `PS3RECOMP_SPURS_WORKER_WAKE=1`
      acorda só o worker que o despacho encheu, x3 em tela cheia +3,5 a
      +7,6% e bem menos quadros acima de 33 ms. Uma amostragem em x2 e x3
      mostrou o quadro como ~14 ms de trabalho da própria thread principal
      mais ~3-4 ms esperando a cadeia de jobs; o giro caiu de ~2,8 para
      ~1,8 ms por quadro, parte dele virando espera numa fila de eventos.
      2026-12-08, x3 sem janela, batalha do forte 200–300 s: os padrões
      58,98 fps; `PS3RECOMP_SPURS_STORE_WAKE=1` 54,09, `SPURS_IDLE_MAX=0`
      51,84, os dois 54,83 -- rejeitados. Sem janela o x3 fica tão perto
      de 60 que o despertar dos jobs não é o que segura o x3 em tela cheia;
      ali o drain da thread do RSX variou de 5 a 17 ms por quadro entre
      execuções com as mesmas configurações (a carga da própria batalha), e
      não com o filtro ligado.
- [x] A thread do RSX mais leve (2026-12-07): a análise do fragment program
      guardada por programa em vez de refeita a cada draw, a arena de
      staging dimensionada pelo último commit em vez de dobrar a partir de
      4 MB, constantes iguais não copiadas de novo, e os acertos do cache de
      vértices desenhados de buffers que ficam na GPU. O drain em x3 foi de
      ~18 para ~11-12 ms por quadro; x2 em janela com vsync voltou a
      59,5-59,7 fps.
- [x] Os helpers NEON de VMX/SPU e a permutação de bytes nativa, medidos com
      o [protocolo do mesmo save](docs/performance.md). Os helpers NEON
      exatos de ponto flutuante estão dentro (execução B2), e o código SPU
      traduzido roda no modo da própria SPU, arredondando para zero, com as
      instruções nativas (`SPU_FLOAT_RZ=1`, padrão). A permutação de bytes
      nativa estava correta (3.160.626 comparações de vetores, 1.533
      checagens do lifter), mas não trouxe velocidade (52,12 fps em
      300–510 s) e foi removida: testada e rejeitada.

### Outras plataformas

- [ ] Windows (experimental, 2026-12-21): compilado do código com o
      [docs/WINDOWS.md](docs/WINDOWS.md) (clang-cl, Vulkan) e jogado pelo
      botão Jogar do app; instalar pelo app continua só no macOS. A luz
      ambiente dos personagens está certa, e a falha no início de uma fase foi
      corrigida (0 em 10 execuções desde então). Em x2 (1440p) a batalha do
      prólogo roda a 23-28 fps (26-27 com PGO): ainda não são 30 estáveis.
      Metade do quadro da thread principal é espera pelos jobs das SPUs,
      com as cinco lanes de jobs ociosas metade do tempo.
- [ ] Android (em andamento desde 2026-12-17, [docs/ANDROID.md](docs/ANDROID.md)):
      um build nativo arm64 da mesma tradução, desenhado com Vulkan,
      empacotado num APK no Mac do jogador a partir do disco dele (o cartão
      Android do app) e nunca publicado. No tablet de teste (Lenovo
      TB390FU, Snapdragon 8s Gen 4, Adreno 825) ele inicia, joga o prólogo
      e chega à luta do capítulo 1, com controles na tela e controles
      físicos. Essa luta em 1152x720 roda a 21–22 fps (18 na manhã de
      2026-12-22, 11–12 em 2026-12-17), com a CPU a uns 102 °C. Próximos
      passos: a velocidade dos módulos de job da SPU (a thread principal
      espera por eles), o clock da GPU livre para o governador (26 fps numa
      execução, repetições pendentes), o travamento no job do solver de
      tecido (uma execução em umas dez) e depois PGO por padrão.
- [ ] Linux: o toolkit compila lá; o port, os scripts de build e o
      app precisam do trabalho que os outros ports fizeram.

### Fora do escopo por enquanto

- Outras regiões e versões do disco (só o `BCUS98132` v01.00 é suportado; o
  EBOOT e os módulos SPU dele seriam outros).

## Feito e concluído

### Boot e pipeline

- [x] Estrutura do port, runner e ferramentas do port do Afro Samurai; o
      toolkit no upstream v0.20.0 com o patch dele trazido junto.
- [x] Boot pelo runtime C: todo stub de troca de TOC é uma função (seis
      TOCs, 4.888 stubs).
- [x] A base de tempo lida pelo `mfspr` TBL/TBU (logos, toda transição
      cronometrada).
- [x] Inglês a menos que o `PS3_LANG` diga outra coisa.

### Do menu ao gameplay

- [x] Instalação dos dados do jogo no HDD (1,6 GB) e o cache do sistema.
- [x] Tela de título, **menu principal**, o vídeo de apresentação do menu, a
      cinemática de abertura do prólogo e a primeira batalha.
- [x] O tamanho da memória de usuário do console: o `PS3_MEM_TRUTH` informa
      os números reais, o jogo pega o heap inteiro de 180 MB e o
      carregamento do ch0 não fica mais preto.
- [x] O prólogo vai até o fim: o carregamento do ch0, a batalha dele, o
      purgatório e o menu com CHAPTER SELECT liberado.
- [x] Entrada no capítulo 1, com a batalha do forte rodando em probes.

### Som

- [x] O mixer SPU do FMOD Ex traduzido direto, `sys_spu_thread_receive_event`
      atendido para threads traduzidas: som.
- [x] O reinício do áudio do FMOD: o `sys_spu_thread_group_terminate` para as
      threads traduzidas, e os grupos terminam e são destruídos sem erro.

### Desempenho

- [x] O policy module do WWS Job Manager traduzido (bytes SPU crus no EBOOT),
      depois os doze job modules e as entradas de métodos virtuais do Havok:
      nada no capítulo 1 roda no interpretador de SPU (5 → 15–18 → 41–48
      fps).
- [x] A PPU roda um quadro à frente (`GCM_WAITFLIP_PPU=2`); as threads SPU
      guardam o motor MFC delas (`SPU_MFC_LOOKUP_CACHE=1`).
- [x] Apresentação na própria thread; modo de ponto flutuante nativo da SPU;
      a contagem de prontos do SPURS sem a trava da instância; QoS dos
      workers e leitura do FIFO a cada 100 µs: o capítulo 1 a 59,7–59,8 fps de
      média em probes limpas.

### Controles

- [x] Um layout de teclado e mouse para jogo de luta corpo a corpo
      (`port/input.toml`).

### Ferramentas e infraestrutura

- [x] `tools/build.sh`: um build por vez, para quando a memória ou o disco
      ficam baixos.
- [x] `tools/probe.sh`: execuções sem janela com uma trava dividida com o
      jogo manual, metadados ao lado de cada log (hash do binário, revisões,
      ajustes), scripts de controle, frame dumps e snapshots.
- [x] `tools/fliprate.py` e `tools/frametimes.py` para números de fps
      honestos; [o protocolo de medição do capítulo 1](docs/performance.md).
- [x] `PS3_EVTQ_RING`: um anel por fila com os últimos envios, recebimentos e
      envios da SPU, despejado quando um recebimento fica bloqueado por mais
      de 4 s; `watch` guarda só contadores e lista também cada SPU que segura
      uma reserva. Com `PS3_WATCH_WORD` (uma palavra do jogo amostrada ao
      longo da execução), as ferramentas que acharam o travamento.
- [x] [`AGENTS.md`](AGENTS.md): o manual de operação para quem (pessoa ou
      agente) trabalha aqui.

## Retribuindo

As mudanças no toolkit ficam num único patch
([`patches/ps3recomp-d81c393e-hs.patch`](patches/)); as que ajudam todos os
ports vão para o [ps3recomp](https://github.com/sp00nznet/ps3recomp) como
pull requests. Abertos agora: #854 e #859.
