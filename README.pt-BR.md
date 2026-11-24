# Heavenly Sword — recompilação estática para PC (macOS)

🌐 [English](README.md) · **Português (BR)**

Um port nativo de **Heavenly Sword** (PS3, disco `BCUS98132`, v01.00) para
**macOS/arm64**, feito com recompilação estática: o código PowerPC e SPU do
jogo é traduzido para C/C++ e compilado num executável nativo, com gráficos
em Metal. Não é um emulador.

Construído sobre o [ps3recomp](https://github.com/sp00nznet/ps3recomp)
v0.20.0, com a estrutura, as ferramentas e o patch de toolkit do
[port do Afro Samurai](https://github.com/erikomis/afro-samurai-recomp) do
autor.

> [!WARNING]
> **Trabalho bem no começo. O jogo ainda não chega a um menu.** Ele inicia,
> roda o laço de frames e começa a carregar, e então fica numa tela preta.
> Não há releases: você compila a partir do seu próprio disco. Só macOS com
> Apple silicon. O que falta está no [ROADMAP.pt-BR.md](ROADMAP.pt-BR.md).

> **Este repositório não contém dados do jogo, firmware, chaves da Sony nem
> nada traduzido deles.** Cada um gera tudo isso localmente a partir da sua
> própria cópia legítima. Projeto de fã, sem afiliação com a Sony Interactive
> Entertainment nem com a Ninja Theory.

## Estado

Em 24/11/2026: boot → CRT e construtores estáticos → FIOS (o I/O de
arquivos da Sony) → SPURS com cinco SPUs e o policy module do WWS Job
Manager rodando → GCM em 1280×720 → as threads do jogo → `game.config`,
`territory.config` e as primeiras 18 entradas do `global.wad` → o laço
principal apresenta frames, pretos.

Duas coisas que este jogo precisou e nenhum port anterior precisou:

- **Seis TOCs.** O EBOOT foi linkado com seis áreas de TOC e 4.888 stubs do
  linker que trocam entre elas. Um desses stubs, fora de qualquer descritor
  de função, faz a chamada do `.init` para os construtores estáticos; sem
  ele no lift, o `r2` voltava com o TOC de outro módulo e o runtime C lia as
  globais da página nula. O `tools/augment_functions.py` agora transforma
  todo stub de troca de TOC em função antes do lift.
- **O WWS Job Manager.** O policy module dele no SPURS é bytes SPU crus no
  EBOOT, não um ELF. O `tools/lift_pm.py` o recorta, confere o fingerprint e
  faz o lift (vindo do port do Resistance 3).

O que se sabe sobre o travamento está no [ROADMAP.pt-BR.md](ROADMAP.pt-BR.md).

## Compilando

Você precisa da sua própria imagem do disco do Heavenly Sword (BCUS98132) e
de um Mac com Apple silicon, as command line tools do Xcode, CMake, Ninja e
Python 3.12.

```sh
tools/setup.sh                 # toolkit, venv do Python, chaves de SELF
ln -s "/caminho/da/pasta/com/a/iso" game_iso
tools/rebuild.sh               # stage, decrypt, analyse, lift, spu, build
tools/run.sh                   # jogar (ou tools/probe.sh <rótulo> <seg> sem janela)
```

O lift são 32 chunks de cerca de 20 MB de C++; o `tools/build.sh` compila
dois ou três por vez e para se a memória ficar baixa.

## Créditos

Veja [CREDITS.pt-BR.md](CREDITS.pt-BR.md).
