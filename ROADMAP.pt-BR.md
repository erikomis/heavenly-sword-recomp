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

## Agora

- [ ] Entrar no capítulo 1: escolhê-lo no menu de seleção a que o prólogo
      volta, e jogá-lo.
- [ ] Módulos de job do WWS (`*_spu_ps3.mod`): os jobs enfileiram e rodam
      hoje pelo interpretador; lift dos módulos que um capítulo enfileira.
- [ ] Uma sessão com controle: o layout de teclado já está; jogar um
      capítulo no pad.

## Depois

- [ ] O launcher (do port do Afro Samurai).
- [ ] O que o patch do toolkit já traz: menu e HUD dentro do jogo,
      DualSense, geração de quadros, supersampling, filtros de imagem.
