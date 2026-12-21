# comum/ — o hardware do PS1 que é igual em todos os ports (0.39.0)

**Licença: MIT** (vale também para port AGPL, como o SOTN). Nada da Sony.

Os dois jeitos de port de PS1 do kit trocam o PS1 em pontos diferentes:

- `ps1/` (recompilação: Tekken 3, Crash, ports do gerador): imita os **registradores** do PS1;
- `psyz/` (decomp em C + PsyZ: SOTN): implementa a **biblioteca** Psy-Q, como a Capcom na Mega Man X Collection.

Abaixo desse ponto o trabalho é o mesmo, e fica aqui, num arquivo só:

| arquivo | o que faz | antes |
|---|---|---|
| `gs_render.c/.h` | GPU do PS1 no GS (VRAM do PS1 em PSMCT16, texturas 4/8 bits por CLUT, semitransparência numa passada, meio texel) | duas cópias (ps1/ e psyz/) com 433 linhas diferentes |
| `cartao_ps1.c/.h` | memory card do PS1 numa imagem `.mcr` de 128 KB | duas cópias; `CARTAO_PS1_LIVRE` liga a regra da libmcrd (psyz) |

`ps1/` e `psyz/` têm arquivos de mesmo nome que só incluem estes (os Makefiles dos ports não mudam).
Corrigir aqui vale para todos. Próximos candidatos: a tela e os modos de vídeo (`ps1/video_gs.c` × `psyz/ps2_tela.c`).
Estudo: `_ESTUDO/estudos/base-comum-ports-ps1-2026-12-21.md`.
