# Regras do time de desenvolvimento

## Sobre o projeto
- Nome: port do Castlevania: Symphony of the Night (PS1 USA SLUS-00067 -> PS2), Retrogames
- Linguagem/stack: C. Jogo = decompilação sotn-decomp (AGPL-3.0) compilada para o EE
  com o ps2sdk (mips64r5900el-ps2-elf-gcc, CMake + `ps2dev.cmake`); Psy-Q substituída
  pelo PsyZ (MIT); backend PS2 do PsyZ em `ps2/psyz_ps2/` (nosso). Os overlays do PS1
  (estágios, chefes, familiares, armas) são ligados no ELF (`ps2/cmake/`).
- Como compilar: `bash ferramentas/ps2_compilar.sh` (antes, uma vez: `ferramentas/pc_compilar.sh console`)
- Como testar: `bash ferramentas/ps2_pcsx2.sh [segundos]` (PCSX2 sem tela, log em
  `../ELF OU ISO TESTE/resultados_logs/pcsx2/`); depois no console pelo OPL
- Fase: etapa 2 — backend vazio (sem desenho, sem som); só log
- Dono: Guilherme (Retrogames Patos de Minas)

## O resto
Instruções completas: `../INSTRUÇÕES IA/LEIA-PRIMEIRO.md` e o catálogo de erros.
Fluxo do time e regras gerais: `~/PROJETOS/CLAUDE.md`.
