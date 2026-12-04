# Pendências do kit para este port

Cada item é do agente deste port: um por vez, com teste na bancada.

## Testes na bancada: modos de vídeo padrão (kit 0.17.0, 04/12/2026)

**Decisão do Guilherme para todos os ports:** o teste na bancada roda em
- **480p 4:3** e **480p 16:9**, com fotos;
- **240p 4:3**, conferido **só pelo log** (quadros/s, VRAM, erros), porque a captura UGREEN não sincroniza 240p;
- **480i 4:3**, só para **fotografar** o que o 240p desenha (mesmo tempo de quadro).

Não há 240p 16:9: o 16:9 só existe no 480p (kit 0.9.6). O ELF de verdade não muda nada.

**O que fazer neste port** (agente do port, com teste na bancada):
1. ELF de teste compilado com `-DKIT_TESTE_VIDEO=$KIT_TESTE_VIDEO` (vem do ambiente; 0 = 480p 4:3, 1 = 480p 16:9,
   2 = 240p 4:3, 3 = 480i 4:3).
2. No começo, antes de abrir o vídeo: `kit_teste_video(&video, &tela, &entrelacado)` de `kit/teste_video.h`.
   Se devolver 1:
   - usar esse modo;
   - não pedir "a imagem apareceu?";
   - não gravar os ajustes;
   - escrever `kit_teste_video_nome(KIT_TESTE_VIDEO)` no log.
3. Script de bancada: com `KIT_SEM_FOTO=1` (240p) não tirar foto, só guardar o log; usar
   `$KIT_TESTE_VIDEO_NOME` no rótulo da pasta de resultados.
4. Rodar tudo com:
   ```sh
   kit/ferramentas/bancada/matriz_video.sh -- <script de teste do port>
   ```
   Ele roda os 4 modos e mostra a tabela.

**Feito (V137–V139, 04/12/2026):** `KIT_TESTE_VIDEO` no `ps2_compilar.sh` → `ps2_tela.c` (o SOTN ainda não tem
AJUSTES: não há confirmação nem gravação a pular), nome do modo no log, `ferramentas/bancada_video.sh` para o
`matriz_video.sh`. Bancada: 480p 4:3, 480p 16:9 e 240p passaram (59,7–60/s no nz0). **Falta a foto do 480i**:
depois do 240p a captura ficou preta (catálogo de erros, 04/12); com a placa de volta,
`kit/ferramentas/bancada/matriz_video.sh -m "480i43 480p43" -- bash ferramentas/bancada_video.sh`.

**No SOTN:** as telas são do kit (`ps2/psyz_ps2/ps2_telas.c`); o `kit_teste_video` entra onde o port escolhe o
modo e grava os ajustes.
