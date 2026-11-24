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

## Agora

- [ ] Tela preta depois da primeira batalha do prólogo: um vídeo Bink e a
      carga da fase seguinte (escritas na página nula em `func_00A2003C`
      durante a carga de `levels/ch0`).
- [ ] A saída do mixer do FMOD num reinício de áudio dispara o limite de
      profundidade de chamadas lifted (`0x1C5A8`); inofensivo até aqui.
- [ ] Módulos de job do WWS (`*_spu_ps3.mod`): lift quando o jogo enfileirar
      jobs.
- [ ] Controles: layout de teclado para um jogo de combate, e uma sessão com
      controle.

## Depois

- [ ] O launcher (do port do Afro Samurai).
- [ ] O que o patch do toolkit já traz: menu e HUD dentro do jogo,
      DualSense, geração de quadros, supersampling, filtros de imagem.
