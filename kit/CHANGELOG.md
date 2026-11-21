# Changelog — ps2-port-kit

## 0.2.0 — 20/11/2026
- Módulo som (`kit/som.h`): saída PCM pelo audsrv (freesd + audsrv embutidos;
  o audsrv é compilado de `iop/audsrv`, cópia do port SMW PS2 com o volume do
  PCM corrigido). Usado pela música XA do Tekken 3 (V47).
- Envio sem esperar o IOP (`kit_som_concluir` / `kit_som_mandar`, cliente RPC
  próprio com `SIF_RPC_M_NOWAIT`): no PCSX2 o VBlank do Tekken foi de ~210 us
  (2 RPCs que esperam a resposta) para ~19 us.
- Testado: PCSX2 (host e captura do SPU2 em WAV). PS2 físico: pendente.

## 0.1.0 — 15/11/2026
- Primeira versão, extraída do port do Tekken 3 (V17):
  controle (libpad, 2 portas), armazenamento (host:/USB, IRX embutidos,
  espera do pendrive), diagnóstico (log em arquivo, relógio do EE).
- Testado: host (compilação), PCSX2 (caminho USB forçado com FORCAR_IOP).
  PS2 físico: pendente.
