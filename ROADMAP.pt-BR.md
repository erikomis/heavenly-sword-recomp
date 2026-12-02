# Roadmap

🌐 [English](ROADMAP.md) · **Português (BR)**

Estado do port nativo de Heavenly Sword (`BCUS98132`, disco v01.00) para
macOS/arm64 e o que vem a seguir. `[x]` = feito e conferido; `[ ]` = a fazer.

## Visão geral (2026-11-30)

- **Roda:** boot, logos, a instalação dos dados do jogo, a tela de título, o
  menu principal e o vídeo de apresentação dele, o prólogo inteiro
  (cinemática de abertura, primeira batalha, o carregamento do ch0, o
  purgatório), a volta ao menu com CHAPTER SELECT liberado e a batalha do
  forte do capítulo 1. Com som o tempo todo. Capturas no [README](README.pt-BR.md).
- **Velocidade:** 59,73–59,78 fps de média em 210 s em probes limpas do
  pátio, nenhum quadro acima de 33 ms (menus e FMV nos 30 do jogo). Os 60
  sustentados na luta mais pesada ainda precisam ser confirmados
  ([protocolo](docs/performance.md)).
- **O único bloqueio conhecido:** um travamento raro no meio da batalha,
  cerca de 1 execução em 40 no build atual (abaixo).
- **App:** o launcher (do port do Afro Samurai) e uma entrada no
  RecompLauncher chegaram em 2026-11-30; a primeira release, v0.1.0, em
  2026-12-01.
- **Ainda não:** o capítulo 1 jogado até o fim, o resto da história, uma
  sessão inteira com controle, Windows e Linux.

---

## O que falta para ficar 100% jogável

### Bloqueios

- [ ] **O travamento no meio da batalha.** A imagem para enquanto o som
      continua. O que já está provado:
  - A thread principal da PPU dorme no semáforo leve do gerenciador de jobs
    (`func_00E24108` → `func_00B6FD7C` → `sys_event_queue_receive`), o
    semáforo de "PPU ociosa" em `[jobmgr+0x4C]`, na fila 5 ou 6. Quem o posta
    é o gerenciador de jobs da PPU, depois de baixar a contagem de espera, e,
    do lado da SPU, o post de semáforo dos job modules (`spu_0000`
    `0x1C298`, que manda o "acorda" por `0x24A50`).
  - No travamento, todas as tasks SPU do Havok estão paradas: quatro esperam
    no semáforo de trabalho vazio (`[jobmgr+0x54]`, fila 7, postado só pela
    thread principal), as outras nos laços do bitmap de slots. Todo o
    trabalho foi pego, e mesmo assim a thread principal ainda espera alguma
    coisa: uma conclusão ou o "acorda" dela se perdeu.
  - Descartados: uma atualização perdida entre o `stwcx` da PPU e o `PUTLLC`
    da SPU (o bitmap de reserva nunca é limpo, o `PUTLLC` compara a linha
    inteira sob a trava da lock line); o pool de tasks sozinho (uma execução
    antiga, sem o pool, também travou); uma palavra velha no mailbox de
    entrada da SPU fazendo o `0x24A50` pular o envio (um rastreio
    `[HSDBG send-skip]` nunca disparou em 10 execuções, e cada task começa
    com um contexto novo).
  - Frequência: 1 travamento nas 13 primeiras execuções no código atual,
    depois 0 em 35 execuções com o rastreio completo das filas de eventos
    ligado (`PS3_EVTQ_RING=all`). Ou o rastreio (um timestamp e operações
    atômicas em cada envio e recebimento) fecha a janela da corrida, ou o
    travamento é mais raro do que parecia.
  - Próximo passo: caçar com o rastreio desligado (ou numa versão só com
    contadores, sem ler o relógio) para ver se o travamento volta, e então
    ler, no momento do travamento, se o "acorda" da SPU para aquele semáforo
    chegou a ser enviado.
- [ ] **Jogar o capítulo 1 até o fim** e validar os checkpoints, as
      transições e os reinícios do áudio além das probes da batalha do
      forte.
- [ ] **O resto da história:** os capítulos não trazem módulos SPU próprios.
      Os 465 WADs do disco (57.492 entradas, 11,5 GB descomprimidos,
      2026-12-02) não têm nenhum ELF de SPU, nenhum módulo de job
      `0xC0DEC0DE` e nenhum ELF ou SELF de PPU; a mesma busca no EBOOT acha
      as 3 imagens e os 12 módulos já traduzidos. Falta: as entradas
      indiretas desses módulos que só um capítulo seguinte alcança, o que
      exige jogar os capítulos; traduzi-las conforme aparecerem.

### Estabilidade

- [x] Dois vazamentos de memória na batalha (2026-12-02): a trava e a
      variável de condição de cada task SPU de vida curta, e descritores de
      textura do Metal sem um pool de autorelease que esvazie. Crescimento do
      heap em 380 s da batalha do forte: 68,6 MB antes, nenhum depois.
- [ ] Engasgos curtos relatados em combate manual no forte. Rodar a mesma
      cena sozinha, sem frame dumps, e olhar os piores intervalos de
      apresentação com `tools/frametimes.py --worst 10 --stall-ms 50`; o
      relato original coincidiu com uma probe automática e usou leitura da
      GPU, então não isola a causa.
- [ ] Corrigir o script automático de navegação entre capítulos e confirmar
      o gameplay pela imagem antes de medir: na probe antiga `ch1fps` os
      dumps mostravam o menu CHAPTER SELECT, então a taxa dela não serve de
      base para o capítulo 1.

### Gráficos

- [ ] Conferir neste jogo, numa janela, os recursos de imagem do toolkit:
      resolução interna, upscaling MetalFX, FXAA e SMAA, nitidez, filtro
      anisotrópico, os filtros de cor e a geração de quadros.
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

- [ ] Ultrawide (21:9 / 32:9): o `PS3_ASPECT` do toolkit do port do inFAMOUS
      2 ainda não está neste patch do toolkit.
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

- [ ] 60 fps renderizados sustentados na luta mais pesada do pátio; as
      execuções pareadas limpas chegaram a 59,73–59,78 de média, com quatro
      a cinco intervalos ≥25 ms e nenhum ≥33 ms em 210 s.
- [ ] As esperas ativas da thread principal nos contadores das lanes do WWS
      (`func_00CAE0E8` / `func_00CADCC8`, cerca de 10% do tempo dela):
      acordar as lanes de job mais cedo em vez de girar.
- [ ] Permutação de bytes nativa e os helpers NEON de VMX/SPU, medidos com o
      [protocolo do mesmo save](docs/performance.md).

### Outras plataformas

- [ ] Windows e Linux: o toolkit compila lá; o port, os scripts de build e o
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
      de 4 s (a caça ao travamento).
- [x] [`AGENTS.md`](AGENTS.md): o manual de operação para quem (pessoa ou
      agente) trabalha aqui.

## Retribuindo

As mudanças no toolkit ficam num único patch
([`patches/ps3recomp-d81c393e-hs.patch`](patches/)); as que ajudam todos os
ports vão para o [ps3recomp](https://github.com/sp00nznet/ps3recomp) como
pull requests. Abertos agora: #854 e #859.
