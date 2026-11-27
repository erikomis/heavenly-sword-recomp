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

| | |
| --- | --- |
| [<img src="docs/screenshots/01-main-menu.png" width="420" alt="Menu principal: Start New Game, Subtitles">](docs/screenshots/01-main-menu.png)<br>O menu principal | [<img src="docs/screenshots/04-prologue-army.png" width="420" alt="O exército de Bohan avançando na cinemática do prólogo">](docs/screenshots/04-prologue-army.png)<br>A abertura do prólogo, em tempo real |
| [<img src="docs/screenshots/03-prologue-battle.png" width="420" alt="Nariko no campo de batalha do prólogo">](docs/screenshots/03-prologue-battle.png)<br>Nariko na primeira batalha | [<img src="docs/screenshots/05-past-the-load.png" width="420" alt="O jogo seguindo adiante no capítulo do prólogo">](docs/screenshots/05-past-the-load.png)<br>Além da carga de fase que antes deixava a tela preta |
| [<img src="docs/screenshots/02-attract-video.png" width="420" alt="O vídeo de demonstração do menu">](docs/screenshots/02-attract-video.png)<br>O vídeo de demonstração do menu (Bink) | [<img src="docs/screenshots/06-chapter-select.png" width="420" alt="O menu a que o prólogo volta">](docs/screenshots/06-chapter-select.png)<br>O menu do retorno, com o CHAPTER SELECT destravado |
| [<img src="docs/screenshots/07-fort-battle.png" width="420" alt="A batalha do forte do capítulo 1">](docs/screenshots/07-fort-battle.png)<br>Capítulo 1: a batalha do forte | |

> [!WARNING]
> **Trabalho em andamento.** O jogo chega ao menu principal, instala os dados
> e joga o prólogo até o fim — a cinemática de abertura, a primeira batalha,
> a carga da fase atrás dela e o purgatório, com som — volta ao menu com o
> CHAPTER SELECT destravado, e a batalha do forte do capítulo 1 roda em
> sondas a 29-45 fps. O capítulo inteiro, e o resto do jogo, ainda não foram
> jogados (veja o roadmap).
> Não há releases: você compila a partir do seu próprio disco. Só macOS com
> Apple silicon. O que falta está no [ROADMAP.pt-BR.md](ROADMAP.pt-BR.md).

> **Este repositório não contém dados do jogo, firmware, chaves da Sony nem
> nada traduzido deles.** Cada um gera tudo isso localmente a partir da sua
> própria cópia legítima. Projeto de fã, sem afiliação com a Sony Interactive
> Entertainment nem com a Ninja Theory.

## Estado

Em 25/11/2026: boot → logos → o aviso de autosave → a instalação dos dados
do jogo no HDD (1,6 GB) e o cache → a tela de título → **o menu
principal** → Start New Game → o prólogo: a cinemática de abertura em tempo
real e a primeira batalha da Nariko são renderizadas, e o mixer SPU do FMOD
toca o som → **a carga da fase ch0 com sua batalha, e depois o purgatório e
o menu com o CHAPTER SELECT destravado → o capítulo 1, cuja batalha do
forte é renderizada** (logos a 60, menus e FMV a 30). Jogar o capítulo inteiro, e o resto do
jogo, é a fronteira (veja o roadmap).

Os testes limpos do pátio registraram **59,73–59,78 FPS renderizados de
média** em 210 segundos, sem nenhum intervalo acima de 33 ms. Os 60 FPS
sustentados ainda não foram comprovados, e um travamento no meio da batalha
ainda pode invalidar um run. Veja o
[protocolo e as limitações](docs/performance.md).

Coisas que este jogo precisou e nenhum port anterior precisou:

- **Seis TOCs.** O EBOOT foi linkado com seis áreas de TOC e 4.888 stubs do
  linker que trocam entre elas. Um desses stubs, fora de qualquer descritor
  de função, faz a chamada do `.init` para os construtores estáticos; sem
  ele no lift, o `r2` voltava com o TOC de outro módulo e o runtime C lia as
  globais da página nula. O `tools/augment_functions.py` agora transforma
  todo stub de troca de TOC em função antes do lift.
- **O WWS Job Manager.** O policy module dele no SPURS é bytes SPU crus no
  EBOOT, não um ELF. O `tools/lift_pm.py` o recorta, confere o fingerprint e
  faz o lift (vindo do port do Resistance 3).

- **O timebase lido via `mfspr`.** O compilador de 2007 lê o timebase como
  `mfspr rX, 268` em vez de `mftb`; o lifter descartava a instrução, o
  relógio do jogo não andava e o fade do primeiro logo ficava em 0 para
  sempre. Corrigido no lifter do toolkit.
- **`sys_spu_thread_receive_event`.** O FMOD Ex roda o mixer numa thread SPU
  raw que espera trabalho com `stop 0x110`; o toolkit não atendia isso em
  threads lifted, e a tela de título travava atrás do mutex do FMOD.
- **O tamanho de memória do usuário do console.** O
  `sys_memory_get_user_memory_size` respondia constantes fixas de 256/192
  MB, o jogo lia um "uso do ELF" de 64 MB na diferença total-disponível e
  criava um heap de 137 MB; os números do console dão 20,7 MB e um heap de
  180 MB. A carga do ch0 esgotava o heap que faltava, uma alocação de 40 KB
  voltava NULL e a tela ficava preta depois da batalha do prólogo. O
  `PS3_MEM_TRUTH` relata os números reais — o total menos os containers, o
  disponível menos a pegada PT_LOAD do ELF — e o jogo pega o heap inteiro.
- **O reinício de áudio do FMOD.** O segundo reinício do FMOD travava: o
  group terminate deixava o mixer lifted bloqueado no `receive` do
  `stop 0x110`, o grupo se recusava a destruir, e o FMOD reconstruía sobre
  um mixer desmontado pela metade e andava por uma conexão de DSP com
  entrada NULL. O `sys_spu_thread_group_terminate` agora para as threads
  lifted.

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
