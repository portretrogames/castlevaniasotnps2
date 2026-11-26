# CLAUDE.md — Castlevania: SOTN, port PS1 → PS2 (SLUS-00067), Retrogames

Este arquivo tem só o que é estável (arquitetura, regras, comandos, ciclo de trabalho).
O estado do projeto (versão atual, bugs abertos, o que foi testado onde) fica em
`../INSTRUÇÕES IA/LEIA-PRIMEIRO.md`; os erros já vistos e corrigidos, em
`../INSTRUÇÕES IA/erros/CATALOGO-DE-ERROS.md`. Regras do time (Copilot, revisores,
nunca apagar sem perguntar, bancada): `~/PROJETOS/CLAUDE.md`.

## Projeto
- **Dono:** Guilherme (Retrogames Patos de Minas). Publicado como Retrogames (`portretrogames`).
- **Base:** `sotn-decomp` (AGPL-3.0-or-later, clone em `referencia/`, fora do git) +
  PsyZ (Psy-Q em C, MIT) + backend PS2 nosso em `ps2/psyz_ps2/` + `kit/` e `gs_render.c`
  vindos do port do Tekken 3. Mudanças no decomp/PsyZ vão como patch em `ps2/patches/`.
- **Código em assembly que o decomp ainda não passou para C:** recompilado no build por
  `ps2/ferramentas/recomp/recomp.py` (overlays) e `armas.py` (dados das armas), com o
  runtime `ps2/psyz_ps2/recomp_rt.[ch]`. O código gerado sai do disco do usuário e fica
  só em `build/`. `conferir.py` confere os endereços no fim do build; nomes que mudaram
  ficam em `apelidos.txt`; bugs do jogo original que não repetimos, em `conhecidos.txt`.
- **Partes do backend:** `ps2_gpu.c` → `gs_render.c` (VRAM do PS1 no GS, tela 640x448
  entrelaçada); som em software (`ps2_som.c`) + `audsrv.irx` + leitor de XA adiantado
  (`ps2_xa.c`); disco lido de `disk1.cue`/`disk1.bin` (`ps2_iso.c`); save do PS1 imitado
  (`cartao_ps1.c`, `ps2_cartao.c`) em `mc0:/SOTNPS2/SOTN.MCR`; overlays relidos de
  `sotn_dados.elf` com soma FNV-1a (`ps2_modulos.c`); `ps2_vigia.c` e `ps2_excecao.c`
  só no ELF de log.
- **Pacote:** `sotn.elf` comprimido (lzma, stub do ps2-packer em 0x1E00000) +
  `sotn_dados.elf` (o mesmo sem compressão, para reler o `.data` das fases) + `sotn_log.elf`.

## Regras
1. **Leia antes de mexer** no LEIA-PRIMEIRO e no catálogo de erros; ao corrigir um erro
   novo, acrescente uma linha no catálogo.
2. **Nada do jogo no git nem no pacote:** `ROM/`, `.bin`, `.cue`, `SLUS_*`, `DRA.BIN`,
   `.ppf`, `.STR`/`.XA`, código gerado do disco, `saves_teste/`, `*.elf`, `build/`, logs.
   `git status` antes de cada commit.
3. **Licença:** o port deriva do sotn-decomp, então o conjunto é AGPL-3.0-or-later e o
   fonte é público. Arquivos nossos do backend levam `SPDX-License-Identifier: MIT`
   (compatível, como o PsyZ).
4. **Português** nas respostas, nos comentários e nas mensagens de commit.
5. **Tipos no EE:** `long` e ponteiros: o EE compila com `long` de 64 bits; no PS1 tudo é
   32 bits. Em structs que espelham dados do PS1, use `int32_t`/`uint32_t`/`s32`/`u32`.
6. **O PCSX2 perdoa o que o console não perdoa.** Funcionar no PCSX2 não prova nada sobre:
   acesso desalinhado (Address Error), endereço fora da RAM (erro de barramento: ex. o
   scratchpad do PS1 em 0x1F800000 passado cru ao C), RAM não zerada, tamanho de IRX
   desalinhado, arredondamento de UV no GS. Todo achado de chefe/fase se confirma na
   bancada.
7. **DMA/GS:** buffers de DMA alinhados a 16 bytes e cache escrita antes do envio
   (`FlushCache(0)`). Observação, não aplicada hoje: pelo manual do GS a largura de uma
   transferência deveria ser múltipla de 64 bits (4 px em CT16); o `gsr_enviar` manda a
   largura original linha a linha (testado alargar: nada mudou).
8. **Desempenho:** 60 quadros/s (16,6 ms). Nada de `malloc` nem quadro de pilha grande no
   laço do jogo. FPU do EE só precisão simples e não-IEEE.
9. **Não invente API:** confira a assinatura em `$PS2SDK/ee/include` ou nos headers do
   PsyZ/kit antes de usar.
10. **Flags de diagnóstico** (`LOG_IMEDIATO`, `SUJAR_RAM`, `CHECA_ALINHAMENTO`, `SEM_XA`,
    `SEM_SOM`, `PS2_SOFTWARE`, `FORCAR_IOP`, `AUTO_START`, `ESTAGIO`, `SAVE`) nunca no
    pacote: o `ps2_pacote.sh` e o `check.sh` zeram todas (lista `LIMPO` nos dois); flag
    nova entra nas duas listas.

## Comandos (dentro de `Codigo/`)
- Antes, uma vez: `bash ferramentas/pc_compilar.sh console`.
- **Build:** `bash ferramentas/ps2_compilar.sh` → `ps2/teste/sotn.elf`.
  Com `LOG=1` → `ps2/teste/sotn_log.elf` (log no pendrive, vigia, tratador de exceção).
- **Build de teste:** `LOG=1 AUTO_START=1 [ESTAGIO=<fase>] [SAVE=<save.mcr>] bash
  ferramentas/ps2_compilar.sh`. O bot lê `roteiro.txt` ao lado do ELF (`FORTE`, `DEUS`;
  o `ps2_chefes.sh` o cria em `ps2/teste/` para o PCSX2; no pendrive fica em `APPS/SOTN/`).
- **Verificação rápida:** `./check.sh` (build com as flags zeradas + git) ou `./check.sh 30`
  (+ 30 s no PCSX2: nenhum aviso `rc: ` do runtime e o jogo ainda desenhando no fim).
- **PCSX2:** `bash ferramentas/ps2_pcsx2.sh [segundos] [rótulo]` → log e fotos em
  `../ELF OU ISO TESTE/resultados_logs/pcsx2/`. Chefes: `ferramentas/ps2_chefes.sh`.
- **Comprimir:** `bash ferramentas/ps2_comprimir.sh <entrada.elf> <saida.elf>`.
- **Pacote (depois de cada commit):** `bash ferramentas/ps2_pacote.sh`
  (`--sem-compilar <pendrive>` para copiar).
- **Bancada (PS2 real no wLaunchELF):** `bash ferramentas/bancada_wle/enviar.sh <arquivo>
  [RODAR=1]` (`FOTOS=n`); chefe sem recompilar: `bash ferramentas/bancada_wle/chefe.sh
  <fase> <save.mcr>` (grava `estagio.txt`; precisa do build de teste no pendrive).
  Trava `/tmp/ps2_bancada.lock`; ao terminar, `ps2ctl off`. Logs se leem no editor de
  texto do wLE (`sotn_log_V*.txt`, `sotn_vigia_V*.txt`); EPC de exceção →
  `mips64r5900el-ps2-elf-addr2line -f -e <o mesmo sotn_log.elf> <epc>`.
- **Revisão:** `~/PROJETOS/revisar.sh HEAD~1` → `revisoes/<data>-completa.md`.

## Ciclo de cada tarefa
1. Ler os arquivos envolvidos e o catálogo de erros.
2. Plano curto (até 5 itens), os 2 maiores riscos e o que está sendo assumido.
3. Mudança pequena e no lugar certo (`ps2/psyz_ps2/`, `ps2/ferramentas/recomp/`,
   `ps2/patches/`, `ferramentas/`).
4. `./check.sh` sem erro; o que for de fase/chefe/hardware, também na bancada.
5. Commit (português, com as linhas de coautoria), `revisar.sh HEAD~1`, conferir cada
   achado (descartados com o motivo), pacote.
6. Atualizar o LEIA-PRIMEIRO (e o catálogo, se foi erro) e reportar: o que mudou, onde foi
   testado (PCSX2 ou console) e como conferir no console.
