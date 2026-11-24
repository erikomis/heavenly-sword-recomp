# Roadmap

🌐 [English](ROADMAP.md) · **Português (BR)**

## Agora: o boot para numa tela preta

Depois das primeiras 18 entradas do `global.wad` o jogo não pede mais nada
ao FIOS e segue apresentando frames pretos. O laço principal
(`func_004F0AD4`) chama a atualização por frame de um estado
(`func_00776080`) a cada frame; algum estado não avança. Ainda não chamados
nesse ponto: `cellAudioInit`, `cellSysCacheMount`,
`cellGameDataCheckCreate2`, o save.

Descartado, cada um com uma execução:

- [x] Um sinal perdido em `sys_cond` (`PS3_COND_SPURIOUS_MS`, agora também
      fora do Windows: nada mudou).
- [x] Uma tela esperando botão (START e X em script: nada mudou).
- [x] Jobs de SPU pendentes: o PPU nunca registra uma lista de jobs no WWS
      Job Manager (o bloco de controle em `0x10327A00` só é escrito na
      inicialização).
- [x] O RSX: os fences (`SET_REFERENCE`) avançam a cada frame.

Próximos:

- [ ] Achar a condição que o estado parado consulta (o que ele lê a cada
      frame, e quem deveria ter escrito).
- [ ] Módulos de job do WWS (`*_spu_ps3.mod` no `global.wad`): despejar e
      fazer o lift com o `lift_jobmods.py` do toolkit quando o jogo enfileirar
      jobs.
- [ ] Áudio (FMOD Ex em SPU, como no Afro Samurai; ATRAC3 pelo `cellAtrac`).
- [ ] Vídeos Bink.

## Depois

- [ ] O launcher (do port do Afro Samurai).
- [ ] O que o patch do toolkit já traz: menu e HUD dentro do jogo,
      DualSense, geração de quadros, supersampling, filtros de imagem.
