# Créditos

🌐 [English](CREDITS.md) · **Português (BR)**

Este port só existe por causa do trabalho abaixo. Obrigado a todos.

## Toolkit

- **[ps3recomp](https://github.com/sp00nznet/ps3recomp)** — Ned Heller
  ([@sp00nznet](https://github.com/sp00nznet)) e
  [colaboradores](https://github.com/sp00nznet/ps3recomp/blob/master/CONTRIBUTORS.md).
  O runtime, as bibliotecas HLE, os lifters de PPU e SPU, o backend Metal e
  o template de projeto de onde partem o `main.cpp`, o `stubs.cpp` e o
  `CMakeLists.txt` deste port. MIT. Construído sobre a v0.20.0 (`d81c393e`);
  as mudanças deste port estão em [`patches/`](patches/).

## Outros ports do autor

- [Afro Samurai](https://github.com/erikomis/afro-samurai-recomp) — a
  estrutura e as ferramentas deste repositório, o runner e o patch de
  toolkit dele, levado aqui para a v0.20.0: o comando JOBLIST do SPURS, o
  mixer SPU do FMOD Ex com pontos de retorno, o menu e o HUD dentro do jogo,
  DualSense, geração de quadros, supersampling e os filtros de imagem.
- [inFAMOUS 2](https://github.com/erikomis/infamous2-recomp),
  [Resistance: Fall of Man](https://github.com/erikomis/resistance-recomp),
  [Resistance 2](https://github.com/erikomis/resistance2-recomp),
  Deadpool e PES 2013 — o código que esses ports levaram ao toolkit, e o
  `tools/build.sh` com as travas de memória e de disco.

## Ferramentas

- [RPCS3](https://github.com/RPCS3/rpcs3) — a referência visual e as chaves
  de SELF: o `tools/fetch_keys.py` as lê do `key_vault.cpp` público dele, num
  commit fixo, só para decriptar o seu próprio disco; nenhuma chave fica
  neste repositório.
- [sp00nznet/twistedmetal](https://github.com/sp00nznet/twistedmetal) — o
  `tools/decrypt_self.py` (MIT), base do decriptador deste port.
- [timboat/demons-souls-recomp](https://github.com/timboat/demons-souls-recomp) — o
  `tools/lift_opt.py` (MIT), os passes pós-lift pelos quais o build Android
  compila o código PPU.
- [Dear ImGui](https://github.com/ocornut/imgui) — Omar Cornut e
  colaboradores, MIT (o menu dentro do jogo, parte do patch do toolkit).
- [PS3 Developer Wiki](https://www.psdevwiki.com/ps3/) — a documentação de
  SELF, GCM e SPURS.
- [SDL2](https://www.libsdl.org/), [glslang](https://github.com/KhronosGroup/glslang),
  [SPIRV-Cross](https://github.com/KhronosGroup/SPIRV-Cross),
  [Capstone](https://www.capstone-engine.org/),
  [pycryptodome](https://www.pycryptodome.org/), CMake, Ninja.

## Jogo

Heavenly Sword © Sony Interactive Entertainment, desenvolvido pela Ninja
Theory e publicado em 2007 pela Sony Computer Entertainment. Este projeto
de fã não é afiliado nem endossado pela Sony Interactive Entertainment nem
pela Ninja Theory, e não contém dados do jogo nem do firmware. Para usá-lo
você precisa da sua própria cópia do jogo.
