# Heavenly Sword — recompilação estática para PC (macOS; Windows e Android experimentais)

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

🌐 [English](README.md) · **Português (BR)**

Um port nativo de **Heavenly Sword** (PS3, disco `BCUS98132`, v01.00) para
**macOS/arm64**, feito com recompilação estática: o código PowerPC e SPU do
jogo é traduzido para C/C++ e compilado num executável nativo, com gráficos
em Metal. Não é um emulador. A mesma tradução também compila para
**Windows** (x86_64, Vulkan ou D3D12, experimental) e **Android** (arm64,
Vulkan, em andamento num tablet Snapdragon).

**Ele inicia, joga o prólogo inteiro e roda a batalha do forte do capítulo
1**, a 59,7–59,8 fps de média em probes limpas do pátio num Apple silicon (os
menus e os vídeos ficam nos 30 do próprio jogo). O [app](#o-app) (última
release: v0.1.4) ou [um terminal](#compilando-a-partir-do-código) recompila o
jogo a partir do seu próprio disco.

| Plataforma | Estado | Como conseguir |
| --- | --- | --- |
| **macOS** (Apple silicon) | ✅ a plataforma principal: prólogo e capítulo 1, 60 fps sustentados na luta mais pesada | [o app](#no-macos), instalado com uma linha no Terminal |
| **Windows** (x86_64) | 🧪 experimental: roda, 23–28 fps na batalha do prólogo em 1440p | [compilado a partir do código](#no-windows-experimental) (Vulkan, ou D3D12) |
| **Android** (arm64) | 🚧 em andamento: inicia, joga o prólogo e o capítulo 1; 21–22 fps na luta do capítulo 1 em 720p num tablet Snapdragon 8s Gen 4, buscando 30 estáveis | [um APK gerado no seu Mac](#no-android-em-andamento) a partir do seu próprio disco |
| **Linux** | ⏳ planejado | |

| | |
| --- | --- |
| [<img src="docs/screenshots/01-main-menu.png" width="420" alt="Menu principal: Start New Game, Subtitles">](docs/screenshots/01-main-menu.png)<br>O menu principal | [<img src="docs/screenshots/02-attract-video.png" width="420" alt="O vídeo de apresentação do menu">](docs/screenshots/02-attract-video.png)<br>O vídeo de apresentação do menu (Bink) |
| [<img src="docs/screenshots/04-prologue-army.png" width="420" alt="O exército avançando na cinemática do prólogo">](docs/screenshots/04-prologue-army.png)<br>A abertura do prólogo, em tempo real | [<img src="docs/screenshots/03-prologue-battle.png" width="420" alt="Nariko no campo de batalha do prólogo">](docs/screenshots/03-prologue-battle.png)<br>Nariko na primeira batalha |
| [<img src="docs/screenshots/05-past-the-load.png" width="420" alt="O jogo seguindo para o capítulo do prólogo">](docs/screenshots/05-past-the-load.png)<br>Depois do carregamento de fase que antes ficava preto | [<img src="docs/screenshots/06-chapter-select.png" width="420" alt="O menu ao qual o prólogo volta">](docs/screenshots/06-chapter-select.png)<br>O menu ao qual ele volta, com CHAPTER SELECT liberado |
| [<img src="docs/screenshots/07-fort-battle.png" width="420" alt="A batalha do forte do capítulo 1">](docs/screenshots/07-fort-battle.png)<br>Capítulo 1: a batalha do forte | |

<sub>Quadros do próprio port rodando num Mac com Apple silicon, compilado a
partir do disco do jogador, nos 1280×720 do jogo. Heavenly Sword © Sony
Interactive Entertainment, desenvolvido pela Ninja Theory; mostrado só para
documentar o port.</sub>

Construído sobre o [ps3recomp](https://github.com/sp00nznet/ps3recomp)
v0.20.0, com a estrutura, as ferramentas, o launcher e o patch de toolkit do
[port do Afro Samurai](https://github.com/erikomis/afro-samurai-recomp) do
mesmo autor. Veja [CREDITS.pt-BR.md](CREDITS.pt-BR.md).

> [!WARNING]
> **Alpha inicial, não jogado do começo ao fim.** O jogo roda do boot até o
> fim do prólogo e entra na batalha do forte do capítulo 1 em macOS com
> Apple silicon; Windows e Android são experimentais. O resto do jogo ainda não foi jogado. O que falta está no
> [ROADMAP.pt-BR.md](ROADMAP.pt-BR.md).

> **Este repositório não contém dados do jogo, firmware, chaves da Sony nem
> nada traduzido a partir deles.** Cada um gera tudo isso localmente a partir
> da sua própria cópia legítima. Um projeto de fã, sem vínculo com a Sony
> Interactive Entertainment ou a Ninja Theory.

## Status

| | |
| --- | --- |
| Boot pelo runtime C (seis TOCs), WWS Job Manager, Havok e FMOD nas SPUs | ✅ |
| Logos, o aviso de autosave, a instalação dos dados do jogo no HDD (1,6 GB) e o cache | ✅ |
| Tela de título, menu principal, o vídeo de apresentação do menu (Bink) | ✅ |
| Prólogo: cinemática de abertura em tempo real, primeira batalha, o carregamento do ch0, o purgatório | ✅ |
| De volta ao menu com CHAPTER SELECT liberado, o capítulo 1 e a batalha do forte | ✅ em probes |
| Som (o mixer SPU do FMOD Ex), reinícios do áudio entre fases | ✅ |
| Desempenho | ✅ 60 sustentados na luta mais pesada do pátio em x1: 59,94 fps em 210 s, o pior quadro 21,3 ms ([protocolo](docs/performance.md)) |
| Travamento no meio da batalha | ✅ corrigido em 2026-12-02: 2 em 20 execuções da batalha do forte antes, 0 em 72 depois (42 com a primeira versão, 30 com a verificada, 2026-12-03); custa cerca de 0,45 fps ([ROADMAP](ROADMAP.pt-BR.md)) |
| Teclado e mouse (layout para jogo de luta corpo a corpo, câmera no mouse, remapeável) | ✅ |
| Controle (DualSense, DualShock 4 e Xbox pelo SDL), vibração | 🧪 no toolkit; falta uma sessão inteira com controle |
| Menu dentro do jogo (F1 / Cmd+, / L3+R3): imagem, áudio, controles, HUD de desempenho | 🧪 no toolkit, ainda não conferido neste jogo |
| Resolução interna, upscaling MetalFX, FXAA / SMAA, nitidez, geração de quadros | 🧪 no toolkit, ainda não conferido neste jogo |
| O app: instalar, recompilar, jogar, ajustes, controles, saves, modo debug | 🧪 novo (2026-11-30), a partir do launcher do Afro Samurai |
| RecompLauncher (`recomplauncher.json`, instalar e jogar sem janela) | 🧪 novo, ainda não listado |
| O jogo inteiro | ❓ o capítulo 1 ainda não foi jogado até o fim |
| Windows | 🧪 experimental: compilado do código ([docs/WINDOWS.md](docs/WINDOWS.md)), jogado pelo app; a batalha do prólogo em 1440p roda a 23–28 fps |
| Android | 🚧 em andamento: um APK nativo arm64 com Vulkan, gerado no seu Mac a partir do seu próprio disco ([docs/ANDROID.md](docs/ANDROID.md)), controles na tela e controles físicos; a luta do capítulo 1 em 720p roda a 21–22 fps num tablet Snapdragon 8s Gen 4, a meta é 30 estáveis |
| Linux | ⏳ planejado |

Detalhes e próximos passos no [ROADMAP.pt-BR.md](ROADMAP.pt-BR.md).

## Baixar e jogar

Em qualquer plataforma você precisa do seu próprio **disco de Heavenly
Sword** (a versão americana `BCUS98132`), como imagem de disco (`.iso`) ou
uma pasta que tenha `PS3_GAME`.

### No macOS

Você precisa de um Mac com Apple silicon.

1. Cole isto no Terminal. O comando instala o app da última release em
   Aplicativos e o abre, sem o aviso de "não pôde verificar":

   ```sh
   curl -fsSL https://raw.githubusercontent.com/erikomis/heavenly-sword-recomp/main/launcher/scripts/install-mac.sh | zsh
   ```

   O app não é notarizado pela Apple (isso exige um Developer ID pago), então
   o macOS desconfia dele quando ele vem de um download pelo navegador. O
   [script](launcher/scripts/install-mac.sh) baixa com o curl, que não marca o
   arquivo assim. Antes de instalar, ele confere o SHA-256 da release e a
   assinatura do app. Rodar de novo atualiza o app e mantém o seu jogo e os
   seus saves.

   Ou baixe o `heavenly-sword-recomp_0.1.4_aarch64.dmg` da
   [release v0.1.4](https://github.com/erikomis/heavenly-sword-recomp/releases/tag/v0.1.4)
   (a [página de releases](https://github.com/erikomis/heavenly-sword-recomp/releases)
   mostra se há uma mais nova) e arraste o app para Aplicativos. Ele é
   assinado ad hoc, mas não é notarizado: na primeira vez o macOS diz que
   "não pôde verificar" se o app está livre de malware. Botão direito > Abrir
   (ou Ajustes do Sistema > Privacidade e Segurança > Abrir Mesmo Assim). Para
   compilar o app você mesmo: `tools/rebuild.sh launcher` (Node 20+ e Rust)
   o coloca em `build/launcher/`.
2. **Início > Instalar o jogo**: escolha a imagem do seu disco ou a pasta
   dele. O app lista o
   que ainda falta no seu Mac (Xcode Command Line Tools, alguns pacotes do
   Homebrew) e depois descriptografa, traduz e compila o jogo a partir do seu
   disco: de 30 a 60 minutos e cerca de 6 GB na primeira vez. Nenhuma chave
   vem com ele: a chave SELF é lida do código público do RPCS3 no seu Mac, só
   para descriptografar o seu disco.
3. **Jogar**.

### No Windows (experimental)

Um build nativo x86_64 desenhado com Vulkan (D3D12 como opção). Ele roda,
mas as batalhas grandes em 1440p ficam em 23–28 fps, ainda não são 30
estáveis. Ainda não há instalador: ele é compilado a partir do código, com
tudo explicado no [docs/WINDOWS.md](docs/WINDOWS.md). Em resumo, num *x64
Native Tools Command Prompt for VS 2022* com LLVM (`clang-cl`), CMake,
Ninja, Python 3.10+ e o Vulkan SDK:

```powershell
.\tools\windows\setup_deps.ps1        # confere os pré-requisitos
python tools\windows\lift_spu.py       # o código das SPUs, uma vez
.\tools\windows\build.ps1 -AllowFull  # o jogo
.\tools\windows\run.ps1 -Fullscreen -ResScale 2
```

O app (`launcher/`) também compila no Windows e abre o jogo pelo botão
Jogar; instalar e recompilar pela janela dele ainda é só no macOS.

### No Android (em andamento)

Um build nativo arm64 desenhado com Vulkan, testado num Lenovo Idea Tab Pro
(Snapdragon 8s Gen 4, Adreno 825). Ele inicia, joga o prólogo e chega à
luta do capítulo 1, com controles de toque na tela ou um controle físico;
essa luta roda a 21–22 fps em 720p, e o tablet esquenta muito. A meta é 30
estáveis.

O APK é gerado no seu Mac a partir do jogo instalado nele (acima), por isso
leva a sua própria cópia e nunca é publicado:

1. Instale o jogo no Mac primeiro.
2. No app, o cartão **Android (experimental)** tem um botão para cada
   passo: gerar o APK (antes ele baixa as ferramentas do Android, com
   versões fixas e conferidas, sem Homebrew, depois que você aceita a
   licença do SDK), instalar no tablet ligado por USB (com a depuração USB
   ligada), copiar o seu jogo para ele e copiar os seus saves. Pelo
   terminal: `tools/android_apk.sh build`, depois `install`, depois
   `push-game` (e `push-saves` para levar os saves do Mac).

Como funciona, o que foi medido e o que vem a seguir:
[docs/ANDROID.md](docs/ANDROID.md).

### RecompLauncher

Pelo [RecompLauncher](https://recomplauncher.com), os mesmos passos rodam sem
a janela do app assim que o jogo estiver listado lá: cada release traz o
`heavenly-sword-recomp-<versão>-macos-arm64.zip`, o app com o
[`recomplauncher.json`](recomplauncher.json) no topo.

## O app

[`launcher/`](launcher/README.md) é um app de desktop (Tauri) que faz tudo
isso sem terminal: Início (a arte do seu próprio disco, JOGAR, ajustes
rápidos, último save, status), Gráficos, Desempenho, Jogo, Controles e
Avançado. É o launcher do port do Afro Samurai adaptado a este jogo.

- **Instalar / recompilar** com barra de progresso: confere e instala as
  ferramentas, monta a imagem do seu disco só para leitura, descriptografa,
  traduz e compila; continua de onde parou depois de fechar ou de uma falha.
- **Gráficos:** janela, tela cheia ou sem borda, monitor, vsync, resolução
  interna (720p a 4K), upscaling **MetalFX**, **FXAA ou SMAA**, filtro
  anisotrópico, nitidez, gama, vibração de cor, contraste, vinheta, granulado
  e predefinições de cor, contador de fps, geração de quadros, e perfis
  prontos (Desempenho / Equilibrado / Qualidade).
- **Controles:** remapear teclado, mouse e controle, câmera no mouse,
  vibração, gatilhos adaptativos, barra de luz e giroscópio do DualSense;
  **áudio** com volume, mudo e saída; o idioma do jogo.
- **Saves:** listar, fazer backup, restaurar, importar/exportar com o RPCS3,
  `.zip`.
- **Modo debug** (Avançado > Modo debug): jogue normalmente enquanto o jogo
  registra o que dá errado, capture um quadro quando algo parecer errado, e
  depois empacote a sessão num `.zip` para uma issue. E um **visualizador do
  log do jogo** que acompanha o log ao vivo.
- **O ícone do seu disco** no Dock para o app e para o jogo (lido do seu
  disco, nunca distribuído).
- **Atalho Jogar** (Início > Status): um ícone "Play Heavenly Sword" na Mesa
  que abre o app e inicia o jogo na hora com os seus ajustes.
- **Adicionar à Steam** (Início > Status, opcional): Heavenly Sword como jogo
  de fora da Steam, com capa feita a partir do seu disco, para abrir pelo
  Big Picture com o controle.

Os ajustes que o jogo não lê num certo build aparecem marcados ou ficam
escondidos: o app procura a chave de cada recurso no executável do jogo antes
de oferecê-lo.

**Dentro do jogo,** F1 (fn+F1), Insert ou Cmd+, (L3+R3 no controle) abre o
**menu do jogo**: imagem (gama, nitidez, FXAA/SMAA, vibração de cor,
contraste, MetalFX, vsync, modo de tela, resolução interna), volume,
controles (remapeamento ao vivo), um HUD de desempenho (fps, tempo de quadro,
CPU/GPU) e **Sair do jogo**.

## Problemas conhecidos

- **Engasgos curtos** relatados em combate manual no forte, ainda não
  isolados da probe automática que rodava ao mesmo tempo.
- Na primeira vez que o jogo mostra um efeito novo, os shaders dele são
  traduzidos, o que trava um quadro; o cache de shaders faz disso um custo
  único.
- O Windows é experimental (compilado do código, abaixo de 30 fps nas batalhas grandes em 1440p); o Linux ainda não é suportado.
- O Android está em andamento: 21–22 fps na luta do capítulo 1 em 720p no
  tablet de teste, cuja CPU chega a uns 102 °C; um travamento raro no job do
  solver de tecido ainda está aberto.

## Em andamento

O que está sendo feito agora (detalhes no [ROADMAP.pt-BR.md](ROADMAP.pt-BR.md)):

- **O capítulo 1 inteiro, depois o resto da história:** checkpoints,
  transições, reinícios do áudio; módulos SPU novos traduzidos conforme
  aparecem.
- **Mais rápido em x3 e x4:** são segurados pela thread principal do jogo e
  pela espera dela pelos jobs da SPU, não pela GPU.
- **O app:** a listagem no RecompLauncher e um teste em janela de todas as
  páginas com este jogo. A partir da v0.1.1 ele se atualiza sozinho
  (Atualizações > Baixar e instalar).
- **Windows:** 30 fps estáveis nas batalhas grandes em 1440p, depois instalar pelo app. **Linux:** planejado.
- **Android:** 30 fps estáveis em 720p na luta do capítulo 1, e menos calor:
  a velocidade dos módulos de job da SPU (o quadro espera por eles), o clock
  da GPU livre para o governador, o travamento no job do solver de tecido.

## Compilando a partir do código

No macOS o app faz tudo isso por você; à mão, num terminal, abaixo. O
Windows é compilado a partir do código como [acima](#no-windows-experimental),
e o APK do Android parte deste build do macOS ([acima](#no-android-em-andamento)).

### O que você precisa

- Um Mac com Apple silicon (testado num M4 Pro, macOS 27).
- A imagem do seu próprio disco de Heavenly Sword (`BCUS98132`).
- Xcode Command Line Tools e Homebrew:

```sh
brew install cmake ninja sdl2 glslang spirv-cross spirv-tools ffmpeg python@3.12
```

### Compilando

```sh
git clone https://github.com/erikomis/heavenly-sword-recomp.git
cd heavenly-sword-recomp
ln -s "/caminho/da/pasta/com/a/iso" game_iso
tools/install.sh               # setup + stage, decrypt, analyse, lift, spu, build
```

O `tools/install.sh` roda o `tools/setup.sh` (o checkout do toolkit em
`../ps3recomp-hs` com o patch deste repositório, o venv do Python, a chave
SELF) e depois as etapas do `tools/rebuild.sh`; rode de novo depois de uma
falha e ele continua de onde parou. `tools/rebuild.sh [etapa ...]` roda
etapas soltas (`stage decrypt analyse lift spu build`, e `launcher` para o
app).

O lift tem 32 chunks de ~20 MB de C++; o `tools/build.sh` compila dois ou
três de cada vez e para se a memória ou o disco ficarem baixos (builds
paralelos sem controle desses chunks já derrubaram a máquina).

## Jogando pelo terminal

```sh
tools/run.sh                   # jogar
tools/probe.sh <rótulo> <segs> # uma execução de teste sem janela (veja o AGENTS.md)
```

O `tools/run.sh` monta a imagem do disco só para leitura, monta a árvore de
arquivos do jogo e segura uma trava para que um segundo jogo ou probe não
comece ao lado dele.

Um controle funciona sem configurar nada: os botões são mapeados pela
posição. O layout de teclado e mouse é feito para um jogo de luta corpo a
corpo:

| Tecla | PS3 |
| --- | --- |
| W A S D | analógico esquerdo (andar, menus) |
| Setas ou mouse | analógico direito (câmera) |
| J / I / K / L | □ / △ / ✕ / ○ (o losango do próprio controle) |
| Espaço | ✕ |
| Q / E | L1 / R1 (posturas de alcance e de força) |
| Z / C | L2 / R2 |
| F / R | L3 / R3 |
| 1 2 3 4 | direcional para cima, baixo, esquerda, direita |
| Return / Tab | START / SELECT |
| Botão esquerdo / direito do mouse | □ / △ |

Um clique no jogo captura o mouse; Esc o solta. Qualquer tecla pode ser
trocada na página **Controles** do app, no menu do jogo, ou à mão no
[`port/input.toml`](port/input.toml) (o formato é o do toolkit: seções de
teclado, botões do mouse, mouse e controle).

| Atalho | O que faz |
| --- | --- |
| Cmd+F ou Option+Return | liga/desliga a tela cheia |
| Esc / Cmd | solta o mouse |
| F1 (fn+F1), Insert ou Cmd+, ; L3+R3 no controle | o menu do jogo |
| Cmd+Q | sai do jogo |

As chaves de ambiente que este jogo quer ligadas vêm ligadas por padrão no
`port/main.cpp` (`hs_defaults()`: o tamanho real da memória de usuário do
console, a PPU rodando um quadro à frente, inglês a menos que o `PS3_LANG`
diga outra coisa...). `PS3_ASPECT=21:9|32:9` desenha uma imagem mais larga:
as câmeras veem mais dos lados na mesma altura e o HUD fica em 16:9 no meio.
A 21:9 não custou fps mensurável na batalha do forte (ainda em verificação
em janela e a 32:9, veja o [ROADMAP](ROADMAP.pt-BR.md)). Formatos mais
estreitos (16:10, 4:3, o 3024:1964 do MacBook) são vert+: a imagem ocupa a
altura e as câmeras veem mais em cima e embaixo. A tela cheia pega o formato
da tela por padrão (`PS3_ASPECT=auto`); em janela fica 16:9.
`PS3_RES_SCALE` (x1 a x4) mantém os alvos pequenos de redução do jogo e a
cena de 2560x1440 em tamanhos que preservam a imagem e a velocidade
(`PS3_RES_SCALE_SMALL=native` e `PS3_RES_SCALE_BIG=fit`, ambos por padrão):
em tela cheia com SMAA, x1, x2 e a escala automática seguram 60 fps neste
Mac; x3 roda a cerca de 51, segurado pela thread principal do jogo.
As chaves de imagem e de controle (`PS3_RES_SCALE`,
`PS3_UPSCALE=metalfx`, `PS3_AA=fxaa|smaa`, `PS3_SHARPEN`, `PS3_ANISO`,
`PS3_WINDOW_MODE`, `PS3_VSYNC`, `PS3_FRAMEGEN`, `PS3RECOMP_METAL_FPS`...) são
as que o app define.

## Correções feitas aqui

O que este jogo precisou e nenhum port anterior tinha precisado:

- **Seis TOCs.** O EBOOT é linkado com seis áreas de TOC e 4.888 stubs do
  linker que alternam entre elas. Um stub, fora de qualquer descritor de
  função, leva a chamada do `.init` para os construtores estáticos; traduzido
  sem ele, o `r2` voltava como a TOC de outro módulo e o runtime C lia as
  globais dele da página nula. O `tools/augment_functions.py` transforma todo
  stub de troca de TOC em função antes da tradução.
- **O WWS Job Manager.** O policy module SPURS dele são bytes SPU crus no
  EBOOT, não um ELF. O `tools/lift_pm.py` o recorta, confere a assinatura e o
  traduz (do port do Resistance 3); os doze job modules que ele carrega e as
  entradas de métodos virtuais do Havok também são traduzidos, então nada no
  capítulo 1 roda no interpretador de SPU.
- **A base de tempo lida pelo `mfspr`.** O compilador de 2007 lê a base de
  tempo com `mfspr rX, 268` em vez de `mftb`; o lifter descartava a
  instrução, o relógio do jogo nunca andava e o fade do primeiro logo ficava
  em 0 para sempre. Corrigido no lifter do toolkit.
- **`sys_spu_thread_receive_event`.** O FMOD Ex roda o mixer numa thread SPU
  raw que espera trabalho com `stop 0x110`; o toolkit não atendia isso para
  threads traduzidas, e a tela de título travava atrás do mutex do FMOD.
- **O tamanho da memória de usuário do console.** O
  `sys_memory_get_user_memory_size` respondia constantes fixas de 256/192 MB,
  então o jogo dimensionava o heap em 137 MB em vez de 180 MB; o carregamento
  do ch0 esgotava esse heap e a tela ficava preta depois da batalha do
  prólogo. O `PS3_MEM_TRUTH` informa os números reais.
- **O reinício do áudio do FMOD.** O terminate do grupo deixava o mixer
  traduzido preso no receive, o grupo então se recusava a ser destruído, e o
  FMOD se reconstruía sobre um mixer meio desmontado. O
  `sys_spu_thread_group_terminate` agora para as threads traduzidas.
- **O capítulo 1 a 60.** A PPU roda um quadro à frente, a apresentação tem a
  própria thread, as SPUs rodam no modo de ponto flutuante nativo, e a
  contagem de prontos do SPURS e a leitura do FIFO não pegam mais as travas
  disputadas: o capítulo 1 foi de 5 fps para 59,7–59,8 em probes limpas.

As mudanças no toolkit vão num único patch,
[`patches/ps3recomp-d81c393e-hs.patch`](patches/), aplicado sobre o
ps3recomp v0.20.0 pelo `tools/setup_toolkit.sh`.

## Estrutura

| Pasta | O que é |
| ----- | ------- |
| `port/` | O port: `main.cpp` (os padrões deste jogo), `stubs.cpp`, `CMakeLists.txt`, o `input.toml` padrão. |
| [`launcher/`](launcher/README.md) | O app de desktop (Tauri): instalar, recompilar, jogar, ajustes, saves. |
| `tools/` | Setup, instalação, recompilação, execução, probes e os scripts de medição. |
| `patches/` | O patch do toolkit (ps3recomp v0.20.0 + as mudanças deste port). |
| `docs/` | [O protocolo de desempenho](docs/performance.md), o manifesto do disco, as capturas acima. |
| `recomplauncher.json` | A entrada do jogo no [RecompLauncher](https://recomplauncher.com). |
| [`AGENTS.md`](AGENTS.md) | Como compilar, testar e depurar aqui sem quebrar o que funciona. |

`analysis/`, `recompiled/`, `port/spu/`, `game/` e `cache/` são gerados a
partir do seu disco e nunca vão para o repositório.

## Licença

O código deste repositório: MIT ([LICENSE](LICENSE)). O toolkit é MIT pelos
seus autores. Heavenly Sword © Sony Interactive Entertainment, desenvolvido
pela Ninja Theory; este projeto não tem vínculo com a Sony nem com a Ninja
Theory.
