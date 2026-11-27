# Roadmap

🌐 [English](ROADMAP.md) · **Português (BR)**

## Feito

- [x] Boot pela CRT (seis TOCs: todo stub de troca de TOC vira função).
- [x] Policy module do WWS Job Manager com lift e rodando.
- [x] Timebase lido via `mfspr` (logos e toda transição temporizada).
- [x] Mixer SPU do FMOD Ex: lift simples, `receive_event` atendido; som.
- [x] Instalação dos dados do jogo no HDD e o cache do sistema.
- [x] Tela de título, **menu principal**, vídeo de demonstração do menu,
      cinemática de abertura do prólogo e primeira batalha.
- [x] O tamanho de memória do usuário do console.
      `sys_memory_get_user_memory_size` respondia constantes fixas de
      256/192 MB; o jogo lia um "uso do ELF" de 64 MB na diferença
      total-disponível e criava um heap de 137 MB em vez dos 180 MB do
      console. A carga do ch0 esgotava o heap que faltava e a tela ficava
      preta. `PS3_MEM_TRUTH` relata os números reais e o jogo pega o heap
      inteiro.
- [x] O reinício de áudio do FMOD. O `sys_spu_thread_group_terminate`
      deixava o mixer lifted bloqueado no `receive` do `stop 0x110`; o
      grupo então se recusava a destruir e o FMOD reconstruía sobre um
      mixer desmontado pela metade, andando por uma conexão de DSP com
      entrada NULL. O terminate agora para as threads, e os grupos
      terminam e se destroem limpo — e a saída do mixer não dispara mais o
      limite de profundidade de chamadas lifted.
- [x] O prólogo até o fim: a carga da fase ch0, a batalha, e o retorno ao
      menu com o CHAPTER SELECT destravado. Teclado e mouse num layout de
      jogo de combate.
- [x] Entrar no capítulo 1 e executar sua batalha no forte em probes.
- [x] Fazer o lift dos doze módulos de job do WWS embutidos no EBOOT e das
      entradas indiretas dos métodos virtuais do Havok, removendo o gargalo
      do interpretador observado nos probes do capítulo 1.
- [x] Deixar a PPU trabalhar um quadro à frente (`GCM_WAITFLIP_PPU=2`) e
      guardar o engine MFC de cada thread SPU (`SPU_MFC_LOOKUP_CACHE=1`).
      O commit `cc79708` relata 38–45 fps no início da batalha do capítulo 1
      e 29–35 no trecho mais pesado; falta confirmar esses números com um
      novo trace capturado.

## Agora

- [ ] Investigar as engasgadas rápidas relatadas no combate manual do forte.
      Repetir a cena sozinha, sem dumps de imagem, e examinar os maiores
      intervalos de apresentação com `tools/frametimes.py --worst 10
      --stall-ms 50`. A sessão original coincidiu com um probe e usou leitura
      de imagem da GPU; ela não permite isolar a causa. O script de execução
      agora impede sessões simultâneas, e o modo silencioso suprime as
      mensagens frequentes de tarefas SPU.
- [ ] Corrigir o script de navegação automática e confirmar visualmente a
      jogabilidade antes de medi-la. No probe local `ch1fps`, as capturas de
      300 s e do final mostram o menu CHAPTER SELECT; os 59,28 pedidos de
      flip/s entre 300–1500 s não validam o combate do capítulo 1.
- [ ] Jogar o capítulo 1 até o fim e validar checkpoints, transições e
      reinícios de áudio além dos probes da batalha no forte.
- [ ] Capturar uma referência reproduzível de desempenho do capítulo 1 com
      os padrões atuais: registrar build, script de entrada e cena, e comparar
      os tempos de quadro com `tools/frametimes.py`, incluindo p95/p99.
- [ ] Verificar nos próximos capítulos se novos módulos SPU ou entradas
      indiretas caem no interpretador, e fazer o lift conforme forem observados.
- [ ] Uma sessão com controle: o layout de teclado já está; jogar um
      capítulo no pad.

- [ ] Diagnosticar o travamento no meio da batalha que invalida os runs do
      capítulo 1. Três probes em três binários diferentes travaram com a
      mesma assinatura: o módulo de jobs WWS `spu_0000` rodando em círculos
      numa linha de fila zerada (`ea=0x1BC02F80`, `0x1038ED80`), o módulo de
      política do SPURS parado pelo watchdog de repetição, presents parados —
      a thread da PPU que alimenta o sistema de jobs parou primeiro. É
      anterior ao QoS, ao poll do FIFO e ao stage reuse (uns três probes em
      quinze), e foi a perturbação que desqualificou os controles A1/B1. Veja
      a [tabela dos travamentos](docs/performance.md).
- [ ] Comprovar 60 FPS renderizados sustentados no pátio pesado; o par
      limpo registrou médias de 59,73–59,78 FPS com quatro a cinco
      intervalos >=25 ms e nenhum >=33 ms em 210 s. Medir a permutação
      nativa no [protocolo com o mesmo save](docs/performance.md).

## Depois

- [ ] O launcher (do port do Afro Samurai).
- [ ] O que o patch do toolkit já traz: menu e HUD dentro do jogo,
      DualSense, geração de quadros, supersampling, filtros de imagem.
