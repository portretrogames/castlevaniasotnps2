# Fase 1 — viabilidade do port Castlevania SOTN (PS1 → PS2)

21/11/2026. Tudo abaixo foi conferido no clone do sotn-decomp (commit `32a9a3f`) e no disco
do usuário, salvo onde diz "a conferir".

## 1. Por que não repetir o caminho do Tekken 3 (psxrecomp)

No Tekken o executável principal foi recompilado para C e os **overlays** (código carregado
do CD depois) rodam num interpretador. No SOTN quase todo o jogo é overlay: cada área do
castelo (`ST/*/*.BIN`, 162 arquivos), cada chefe (`BOSS/`, 72), os familiares (`SERVANT/`),
as armas (`BIN/WEAPON0/1.BIN`) e o Richter (`BIN/RIC.BIN`). Com o caminho do Tekken, a maior
parte do jogo rodaria interpretada: lento e difícil de corrigir.

## 2. O caminho escolhido: sotn-decomp + PsyZ + backend PS2

- **sotn-decomp** (github.com/Xeeynamo/sotn-decomp, AGPL-3.0): decompilação em C do jogo,
  versão de referência US SLUS-00067 (a mesma do disco do usuário). Projeto ativo (último
  commit 21/11/2026).
- **PsyZ** (github.com/Xeeynamo/psyz, MIT, submódulo `tools/psyz`): reescreve a Psy-Q
  inteira (libgpu, libgte, libspu, libsnd, libcd, libcard, libetc, mdec...) em C portável.
  Não tem BIOS, MMIO nem chips emulados: o jogo chama a Psy-Q e o PsyZ fala direto com um
  backend. Backends existentes: SDL3 (PC: Linux, Windows, macOS), WebGL e **PSP**
  (`psyz/src/psp`: `psp_gpu.c` 2.865 linhas, `psp_sas.c`, `psp_audio.c`, `psp_input.c`,
  `psp_file.c`). Suporta 32 bits (i686, PSP), que é o caso do EE do PS2.
- A decomp já tem um **alvo PC** (`src/pc/`, `CMakeLists.txt`) que compila o jogo com o PsyZ
  e lê os arquivos de dados extraídos do disco (`SOTN_DATA_DIR`, ex.: `BIN/F_GO.BIN`,
  `SERVANT/FT_00x.BIN`).

**O port PS2 = esse alvo PC + um backend `ps2` novo no PsyZ**, modelado no do PSP:

| Backend PSP | Backend PS2 (a fazer) | Reaproveita |
|---|---|---|
| `psp_gpu.c` (sceGu) | `ps2_gpu.c`: primitivas da Psy-Q → GS (gsKit/dmaKit) | `gs_render.c`/`gpu.c` do Tekken (VRAM do PS1 no GS, CLUT 4/8 bits, transparências) |
| `psp_sas.c` + `psp_audio.c` | `ps2_spu.c`: SPU do PsyZ em software no EE → PCM pelo audsrv; **ou** a SPU2 do PS2, que toca ADPCM do PS1 nativamente (a avaliar) | `kit/som.h` |
| `psp_input.c` | `ps2_input.c` | `kit/controle.h` |
| `psp_file.c` | `ps2_file.c`: arquivos do disco no pendrive (`mass:`) / `host:` | `kit/armazenamento.h` |
| `psp_log.c`, `psp_startup.c` | log no pendrive, início | `kit/diagnostico.h` |

Pontos a favor: o GS faz as 4 transparências do PS1 com a fórmula de mistura dele; o EE
(294 MHz) roda C nativo de um jogo feito para 33 MHz; o PSP, com RAM parecida (32 MB),
já roda o PsyZ.

## 3. O que falta na decomp (medido: `INCLUDE_ASM` por pasta)

- **Zerados (100% C):** `dra` (motor do jogo), `ric`, `maria`, todos os familiares
  (`tt_000`–`tt_006`) e todos os estágios menos três.
- **Ainda com assembly:** `main` 2 funções, `weapon` 12, estágios `tek` 80, `rno4` 22,
  `sel` 3; chefes `bo0` 36, `bo2` 8, `bo4` 8, `bo6` 73, `bo7` 21, `rbo1` 19, `rbo2` 25,
  `rbo5` 12, `rbo6` 2, `rbo8` 9.
- Na versão PC de hoje entram 53 overlays; **ficam de fora** `tek` e os chefes `bo0`, `bo2`,
  `bo4`, `bo6`, `bo7`, `rbo1`, `rbo2`, `rbo6`, `rbo8`. A conferir: quais desses estão no
  caminho obrigatório do jogo e o que a versão PC faz ao entrar neles.
- Saídas para essas lacunas: (a) acompanhar a decomp, que avança toda semana; (b) recompilar
  só essas funções com o psxrecomp (já usado no Tekken), ligadas como C; (c) decompilar
  nós mesmos as que bloquearem o jogo.

## 4. Riscos

- **Memória:** o alvo PC liga todos os overlays no executável (`HARD_LINK`). Medir o tamanho
  do ELF para o EE; se passar do confortável nos 32 MB, carregar overlays sob demanda
  (o PsyZ tem `psyz_add_module`/`module_*.c` para isso).
- **Desenho:** a parte mais difícil (como no Tekken): texturas e CLUT que o jogo escreve na
  VRAM, janelas de textura, ordem de desenho. Medir no console.
- **Som:** a SPU em software custa CPU do EE; a SPU2 nativa pode economizar, mas é mais
  trabalho de integração.
- **Vídeos `.STR` (MDEC):** o PsyZ tem `mdec.c`; o Tekken mostrou que a velocidade do vídeo
  no EE precisa de cuidado.
- **Tradução:** o texto em PT-BR precisa entrar no fonte (ver o `LEIA-PRIMEIRO.md`).

## 5. Plano por etapas

1. **Base no PC:** compilar a versão Linux do sotn-decomp no PC dele com o disco dele
   (`disks/us`), jogar alguns minutos. Prova que a base funciona antes de mexer no PS2.
2. **PsyZ no ps2sdk "sem tela":** compilar PsyZ + jogo para o EE com um backend vazio
   (desenho descartado, sem som), rodar no PCSX2 com log: mede o tamanho do ELF, a RAM e se
   o jogo anda (quadros contados no log).
3. **Desenho** (`ps2_gpu.c`) até a tela de título e a abertura (prólogo do Richter).
4. **Controle e arquivos do pendrive** → teste no console pelo OPL.
5. **Som** (SPU, XA das vozes/música, CDDA da faixa 2).
6. Vídeos, memory card (save), tradução, lacunas da decomp, abertura/créditos da Retrogames
   como nos outros ports.
