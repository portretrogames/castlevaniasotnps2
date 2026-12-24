# Erros do ps2-port-kit (em aberto, corrigidos, armadilhas)

**Regra (Guilherme, 02/12/2026):** toda novidade ou erro do kit é registrado AQUI, na base,
no mesmo commit da mudança: novidade no `CHANGELOG.md`, erro neste arquivo (achado, causa,
correção, versão, onde foi testado). Depois, o resumo vai também para
`PORT RETROGAMES/PS2/Playstation 2/_ESTUDO/ESTUDO_KIT_PS2_PORT.md`, e a cópia nos ports é
atualizada com `ferramentas/sincronizar.sh`. Erro que é do jogo (e não do kit) fica no
catálogo do port (no Tekken: `INSTRUÇÕES IA/erros/CATALOGO-DE-ERROS.md`).

Onde foi testado: **host** (gcc no PC), **PCSX2**, **PS2** (console real). O PCSX2 não prova
o console.

## 1. Em aberto

| ID | Módulo | Problema | Situação |
|---|---|---|---|
| K13 | `ferramentas/criador` (`criar.js`, `montar_criador.py`, `modelo.html`) | O criador leva **um ELF só**. O SOTN entrega o `sotn.elf` comprimido (3,3 MB, boot rápido do pendrive) e, ao lado, o `sotn_dados.elf` sem compressão (16,5 MB), de onde relê o `.data` dos overlays. O `nucleo.js` já aceita `extras`, mas o `criar.js` e a página não têm como passar um arquivo do port. | Proposta do SOTN (04/12): `--extra ARQ` no `criar.js` e no `montar_criador.py` (embutido como o ELF), indo para a pasta APPS e a raiz da ISO. Até lá o SOTN usa o ELF sem compressão sozinho (`ferramentas/ps2_criador.sh`): funciona, a página fica com 21 MB e o boot do pendrive é mais lento. |
| K12 | `src/controle.c` (módulos X) | BIOS com `rom0:XSIO2MAN` e sem `rom0:XPADMAN`: o controle para em "XPADMAN falhou" (não dá para cair no `rom0:PADMAN` com o XSIO2MAN carregado). O RnRR antes usava um padman embutido como reserva. | Aberto, sem BIOS conhecida assim (03/12). Se aparecer: embutir o padman do PS2SDK como reserva só com `kit_controle_modulos_x`. |
| K11 | `src/monitor.c` + `iop/rgmon` | Travamento intermitente (1 em ~10 no PS2 real, 03/12) logo depois de o `rgmon.irx` carregar: o EE não chega ao "monitor: ativo" e a tela fica no PS2LINK. | Aberto, intermitente: o laço de diagnóstico com marcas `printf` por passo rodou 10/10 sem travar (03/12) — não reproduziu. Se voltar, rodar com as marcas para ver o passo. |
| K1 | `ps1/gs_render.c`, `ps1/gpu.c` | Pendências da extração (PLANO_KIT, etapa 2): leitura VRAM→CPU só pela sombra em RAM; render-to-texture em páginas de 4/8 bits; sprites espelhados (bits 12/13 do E1 ignorados no caminho do GS; o caminho em software trata); custo por polígono (RGBAQ repetido em cada vértice de polígono de cor única). | Aberto. O Tekken 3 não depende disso; outro jogo pode depender. |
| K2 | `ps1/io.c` | O contador dos timers usa a diferença de ciclos em 32 bits (33,8688 MHz): dá a volta a cada 126,8 s. Um timer livre, com IRQ em modo repetir, que fique mais que isso sem ser reescrito pode receber uma rajada de até 64 IRQs e saltar de fase. | Aberto. O Tekken rearma o timer 2 todo quadro (não sente). Revisão da equipe, 01/12. |
| K3 | `ps1/io.c` | Pulo de quadro do orçamento da GPU: decide pelo 1º comando do nó da OT e descarta o nó inteiro; um comando de estado (E1–E6) que venha depois de um desenho no mesmo nó se perde. | Aberto. Só age com o EE acima do orçamento. Revisão 01/12. |
| K4 | `ps1/io.c` | Pulo do redesenho igual (dedup): uma lista curta (< 200 nós) entre duas listas grandes iguais não invalida a referência; a geração da VRAM é guardada depois da lista (transferência dentro da própria lista). | Aberto, sem efeito visto no Tekken. Revisão 01/12. |
| K5 | `ps1/bios_hle.c` | `WaitEvent` de timer/VBlank sem tratador registrado (`SysEnqIntRP`/saída própria) nunca termina; ponteiros do jogo no scratchpad (0x1F800000) passados à BIOS (cartão, `GPU_cwp`) caem na RAM baixa pela máscara. | Aberto. O Tekken não chega lá. Revisão 01/12. |
| K6 | `ps1/mdec.c` | DMA1 cancelado deixa a saída pendente no MDEC; pedido maior que `SAIDA_MAX` perde macroblocos. | Aberto. Revisão 01/12. |
| K7 | `ps1/cdrom.c` | Espera bloqueante (`fileXioWaitAsync(FXIO_WAIT)`) sem prazo: se o IOP parar de responder, o laço fica preso. | Aberto. Revisão 01/12. |
| K8 | `iop/audsrv` | Desde o 0.3.4 até um bloco pode ficar retido na fila (toca silêncio até chegar o bloco inteiro): `audsrv_wait_audio` com tamanho perto da fila inteira pode não voltar. | Aberto. Tekken e SOTN não chamam `audsrv_wait_audio` (usam `audsrv_available`). Revisão 01/12. |
| K14 | Crash 3 (código carregado do disco, interpretador) | Depois do "Novo jogo" a cena do quintal (Coco e o notebook) vai direto ao plano final e para: a fala toca até o fim, o CD fica ocioso, o laço principal roda, mas a cena não passa para a próxima (no mednafen dura ~42 s e segue). Já descartados: dados do CD, som/SPU2, tempo de busca, V48, load delay (0.31), IRQ da SPU, r0, GTE. | Contorno no port (V64, 0.32.0): som e CD parados por 8 s sem o jogador apertar nada → o port aperta triângulo/quadrado/bola/X (um por tentativa); o jogo pula a cena e chega à sala dos portais (testado no PS2, 19/12). Causa real em aberto. |
| K9 | `src/cartao.c` + cartão dos jogos | Cartão trocado no meio de uma gravação em etapas: o kit continua na mesma porta e pode gravar no cartão novo. | Aberto, raro. Vale para o Tekken e o SOTN. Revisão 01/12. |

### K-MEM1 (0.35.1, corrigido) — leitura da ROM da BIOS do PS1 (região) parava o jogo
- **Problema:** Yu-Gi-Oh FM (port de teste do `novo_port_ps1.sh`) voltava ao navegador do PS2 ~2 s depois da abertura.
- **Causa:** o jogo lê 0xBFC7FF52, a letra da região no fim do texto "System ROM Version ..." da BIOS do PS1; o
  `ps1/memory.c` não tinha a ROM no mapa e chamava `abort()`.
- **Correção:** ROM só de leitura com o texto da versão e a região (`PS1_BIOS_REGIAO`, padrão 'A'); o resto lê 0.
  Acesso fora do mapa passa a dizer o endereço antes do `abort()`.
- **Testado:** PCSX2 (tela título a ~57 quadros/s) e **PS2 real** (bancada, 19/12, 75 s: tela título "PUSH START BUTTON").

### Armadilha (19/12/2026) — código gerado gravando no r0
- **Problema:** Crash 2 caía ao entrar na sala dos portais (callback de VSync saltando para 0, ponteiros
  0x0F0F0F0F). **Causa:** `mfc2 zero, $9` (0x80042E08, usado só para esperar a GTE) virava
  `cpu->gpr[0] = gte_read_data(...)`: o r0 ficava com lixo e todo `beqz`/`move ..., zero` errava.
- **Correção:** no port (tools/transformar_gerado.py, V63) toda escrita `cpu->gpr[0] = X;` vira `(void)(X);`.
  Vale para qualquer port: conferir com `grep 'cpu->gpr\[0\] = ' gerado/`.
- **Testado:** PS2 real: o Crash 2 passa da sala dos portais e entra na fase.

### K-BIOS5 (0.30.0, corrigido) — Crash 2 sem controle depois da 0.29.0
- **Problema:** Crash 2 não respondia aos botões na tela título (só demonstrações).
- **Causa:** a 0.29.0 parava de gravar nos buffers do InitPAD depois de qualquer B0:57. O Crash 2 usa a libapi
  antiga: `_patch_pad` também chama o B0:57, mas o jogo continua lendo o controle pelos buffers (0x80069920,
  0x8006996C, 0x22 bytes) que a BIOS enche no VBlank.
- **Correção:** a BIOS só para se o jogo mandar comando de controle pela SIO (`ps2_pad_sio_jogo`).
- **Testado:** PS2 real (bancada): Crash 2 entra em "Novo jogo" e chega à sala dos portais.
- **Engano registrado:** a 0.29.0 dizia que o Crash 2 "parou de cair" com ela: sem controle ele só ficava nas
  demonstrações. A queda continua (C2-1 no port, em aberto): no Crash 2, ao entrar na sala dos portais, rotina em
  assembly de desenho (0x8003CD0C) lê um ponteiro lixo (0x0F0F0F0F). Não depende da BIOS do controle nem de IRQ
  (cai do mesmo jeito com a IRQ adiada fora dessas rotinas).

### K-BIOS4 (0.29.0, corrigido) — BIOS gravava nos buffers da libpad depois do _patch_pad
- **Problema:** Crash 3 parado na tela título (não respondia aos botões).
- **Causa:** a 0.28.0 atualizava os buffers do InitPAD a cada VBlank mesmo depois do `_patch_pad` da libpad
  (que no PS1 desliga a leitura da BIOS): os buffers da libpad eram sobrescritos.
- **Correção:** depois do GetB0Table (B0:57) a BIOS não grava mais nesses buffers.
- **Testado:** PS2 real (bancada).

### K-BIOS3 (0.28.0, corrigido) — controle pela BIOS não existia
- **Problema:** Crash 1 rodava (menu, demonstrações) mas não respondia a nenhum botão.
- **Causa:** a PadInit/PadRead da PsyQ usa B0:15/B0:16 (Crash 1) ou InitPAD/StartPAD (Crash 2): quem lê os
  controles é a BIOS, no VBlank. A BIOS HLE só imitava a SIO (o caminho da libpad do Tekken).
- **Correção:** B0:12-16 e a atualização no VBlank (`bios_pad_vblank`).
- **Testado:** PS2 real (bancada).

### K-BIOS2 (0.27.0, corrigido) — GetB0Table devolvia 0 e a libpad saltava para 0x884
- **Problema:** Crash 2 voltava ao navegador do PS2 no começo (depois de InitPAD/StartPAD).
- **Causa:** `_patch_pad` da libpad (PsyQ) lê `GetB0Table()[0x5B]` e chama base+0x884/0x894 da BIOS; com B0:57
  devolvendo 0, saltava para 0x884 (fora do código: `abort()`).
- **Correção:** tabelas B0/C0 falsas na RAM do kernel e as duas rotinas internas tratadas como "volta".
- **Testado:** PS2 real (bancada).

### K-BIOS1 (0.26.0, corrigido) — BIOS A0:13/14 e libc A0 não implementados
- **Problema:** Crash 1 voltava ao navegador do PS2 logo depois do `CD_sync` (sem mensagem: `abort()` na versão limpa).
- **Causa:** chamada da BIOS não tratada devolve v0 = 0 sem fazer nada. O setjmp (A0:13) não gravava o `jmp_buf`,
  e o `SetCustomExitFromException` ficava com ra = 0: a 1ª IRQ saltava para 0. Depois, memcpy/strcpy/strlen
  (A0:2A/19/1B) vazios davam ponteiro lixo ao alocador do jogo (leitura em 0xFFFFFFEC).
- **Correção:** `ps1/bios_hle.c` implementa setjmp/longjmp e a libc da tabela A0.
- **Testado:** PS2 real (bancada, PS2LINK), Crash 1 chega na abertura. Tekken 3 não usa estas chamadas.
- **Armadilha:** para achar chamada da BIOS que falta, ELF de diagnóstico que imprime cada (tabela, número) a primeira vez.

## 2. Corrigidos

### 23/12/2026 — C18: o disco e o som paravam o jogo (0.55.0, PS2 real, Crash Collection)
- **Leitura fora da sequência esperada na thread do jogo** (`ps1/cdrom.c`). Cada vez que o jogo mudava de lugar no
  disco, o `ler_setor` pedia 32 setores e esperava: uns 100 ms no USB 1.1, um quadro de 50 ms ou mais na bancada.
  Em jogo que busca pedaços de fase o tempo todo (os três Crash) é uma travadinha a cada pedaço. Correção:
  `ps2_cdrom_sem_espera` (thread de leitura; o setor sai quando os dados chegam). Opção do port; desligada, é o
  comportamento de antes.
- **Pacote de som cheio esperado na thread do jogo** (`ps1/spu.c`, `kit_spu1_esperar`): 14 ms por pacote com
  amostras. Correção: `ps2_spu_sem_espera` (fila de até 8 pacotes, mesma ordem).
- **Medida de cadência feita de dentro do laço de despacho** (era do port, mas a armadilha é geral): a hora da troca
  de quadro era a hora em que o laço olhava a tela. Com chamadas diretas (menos voltas do laço) apareciam pares
  de quadro "longo/curto" que não existiam, e eu os contei como quadros atrasados. Correção: `ps2_gpu_troca_t`
  (a GPU guarda a hora da troca).
- Lição: **nada que espere o IOP pode ficar na thread do jogo**. Para achar quem espera: perfil do kit, linha
  `PERFIL: fora por zona` (0.55.0).

### 23/12/2026 — C17: revisão geral (0.52.0)
- **Criador dos três Crash com os dados do Tekken 3.** O `criador/jogo.js` e o `criador/testar_jogo.js` de cada Crash
  eram cópias do Tekken: tamanhos e CRC das faixas do Tekken e o teste procurando `TEKKEN3\SLUS_004.02`. O criador
  recusava qualquer disco do Crash e o `make test` dos três parava em `ErroDisco OUTRO_JOGO`. Correção: o teste
  passou para o kit (`ferramentas/criador/testar_jogo.js`, lê o `criador.json` e o `jogo.js` do port) e o `jogo.js`
  do Crash aceita qualquer cópia (`T1 = 0`), conferindo pelo SYSTEM.CNF. Lição: arquivo copiado de outro port com
  dado do jogo dentro tem de ser conferido com o disco do jogo novo.
- **`sincronizar.sh --conferir` reprovava por texto.** Uma anotação nova no `ERROS.md` da base (sem mudança de
  código) derrubava o `check.sh` de todos os ports. Agora diferença só em CHANGELOG/ERROS/README da raiz avisa e passa.
- **Acessos sorteados ao hardware do PS1** (`ps1/testes/fuzz_io.c`, ASan + UBSan): 160 milhões de leituras e
  escritas em registradores, comandos de GPU e DMA sem erro de memória. Um DMA sorteado de centenas de MB demora
  minutos (é cópia de verdade, não trava): o teste limita o tamanho do bloco.
- Avisos do `-Wshadow`/`-Wformat` em `ps1/gpu.c`, `ps1/cdrom.c` e `comum/gs_render.c` corrigidos (sem efeito no ELF).

### 17/12/2026 — C16: perfil do EE (0.24.0 → 0.24.1), revisão ChatGPT + Gemini
- `kit_perfil_liga` não conferia o retorno das chamadas ao kernel: com o AddIntcHandler2 recusado, o timer 1 ficava
  ligado sem tratador (o pedido EQUF nunca era limpo). Corrigido na 0.24.1, desfazendo o que já tinha sido criado.
- `perfil_resumo.py` travava esperando o stdin do addr2line quando o log não tinha linhas de balde.
- Achados aceitos só como aviso no `perfil.h`: printf da thread do perfil pode se misturar ao do jogo; baldes não
  são liberados (um perfil por execução). Testado no PCSX2.

| ID | Versão | Módulo | Problema → correção | Testado |
|---|---|---|---|---|
| C16 | 0.56.0 (antes de sair) | `snes/mistura.h` | Contas MMI erradas só no EE: 257 mil erros em 4,9 milhões na primeira versão, 2,1 milhões na segunda; no PC, zero. O GCC do ps2dev (15.2) trata `mode(TI)` (128 bits) como dois registradores de 64: ao carregar, copiar ou guardar o valor em C ele usa `ld`/`move`/`sd`, e a instrução MMI enxerga só a metade de baixo (visto no desmonte: `ld v0`, `ld v1`, `pand ...,v0`). → **Nenhum valor de 128 bits passa pelo C**: o laço inteiro é um `asm` só, com `lq`/`sq` e as constantes montadas lá dentro. Vale para qualquer MMI novo do kit ou dos ports: conferir o desmonte e testar no EE. | PS2 (`snes/testes/teste_ps2.c`: 0 erros em 4,9 milhões) |
| C15 | 0.23.0 | `iop/audsrv/src/ps1spu.c`, `include/kit/som_spu1.h` | O bloco de dados de um pacote kit_spu1 só pode ter até 8 KB (o IOP copia no `trans_buf`); maior, o IOP para o pacote ali, sem contar erro, e o resto (registradores, KON) se perde. Achado ao ligar a SPU2 no SOTN (o primeiro envio mandava 16 KB por bloco). → `KIT_SPU1_DADOS_MAX` no cabeçalho; o SOTN corta os blocos nele. Revisão da 0.23.0: a limpeza da área de eco do núcleo 1 começava em mBASE x 8 (mBASE do libspu como 0xFFFE não é múltiplo de 64: DMA desalinhado) → começa no bloco de 64 bytes; desligar o efeito do núcleo 1 com o bit 2 deixaria a área parada em laço → o bit 2 só liga a entrada molhada do PCM (MMIX). | PCSX2 (SOTN V177–V179, gravando o som) |
| C14 | 0.14.0 | `src/trapacas.c` | K14: o `trapacas_aplica` só servia para a RAM do PS1 (ou a WRAM do SNES) num bloco contíguo; port nativo (SOTN, sotn-decomp em C) não tem onde escrever um `80097BA0 ...`. → `trapacas_aplica_cb(t, ler, escrever, ctx)` (o port traduz o endereço para a variável dele) e `trapacas_confere_cb` (a trapaça com algum endereço desconhecido sai inteira); o `trapacas_aplica(t, ram)` virou o caso da RAM contígua, com o mesmo resultado. | host (`ferramentas/testar_trapacas.c`), EE (compilado sem aviso) |
| C13 | 0.12.0 | `ferramentas/sincronizar.sh` | A base tinha `.equipe/` (revisão da equipe rodada nela) e o `sincronizar.sh --conferir` via diferença com a cópia de todos os ports: o `check.sh` de cada port falhava. `.equipe` e `revisoes` no `FORA`. | host (`--conferir` no Tekken, 03/12) |
| C12 | 0.7.0 | `exemplo/Makefile` | K10: o `kit.mk` entra antes do `all:` e a regra do `audsrv.irx` virava o alvo padrão; `make` sem alvo não gerava o ELF. `.DEFAULT_GOAL := all` (o `rgforge` já fazia `make all`). | host (rgforge novo + compilar, 03/12) |
| C1 | Tekken V61 → kit 0.5.0 | `ps1/gs_render.c` | O autoteste do boot passava 3000 polígonos aleatórios pelo cache de texturas de verdade e descartava a fila sem limpar o estado: fatias "enviadas" sem envio (acerto falso) e `blocos_textura` cheio, anulando a economia da limpeza de tela desde a V29. Estado zerado no fim do autoteste. | PS2 (Tekken V61, pendrive) |
| C2 | Tekken V61 → 0.5.0 | `ps1/bios_hle.c` | Laço da espera do quadro conferia IRQs a cada 256 desvios quando não havia música (até ~0,8 ms de atraso no passo seguinte): agora a cada 4. | PS2 |
| C3 | Tekken V61 → 0.5.0 | `ps1/video_gs.c` | Exibição desligada pelo jogo com o GS = última imagem parada; agora tela preta (também depois de vídeo de 24 bits). | só compilado; a tela preta não foi conferida no console |
| C4 | Tekken V61 → 0.5.0 | `ps1/som.c` | CD-DA reamostrava sem calcular o ganho (mudo antes do 1º XA). | só compilado (o CD-DA tocando não foi conferido de novo) |
| C5 | Tekken V61 → 0.5.0 | `ps1/io.c`, `ps1/cdrom.c`, `ps1/cartao_ps1.c` | Bits 11/12 dos timers em 16 bits; FIFO do CD lida em 16/32 bits; `fileXioRead` que falha não colhe resultado velho; antecipação descartada invalida a posição; limite da transferência do cartão sem estouro; `sync.l` da fila do GS com clobber "memory". | host + PS2 (jogo normal: boot, abertura, luta, save/load) |
| C6 | 0.3.4 (do SOTN) | `iop/audsrv` | Fila com menos de um bloco passava o cursor de leitura do de escrita (som velho, falas e música picotando). Toca silêncio sem andar o cursor; 4 bytes sempre livres. | PS2 (SOTN e Tekken V61) |
| C7 | 0.3.4 (do SOTN) | `src/cartao.c` | `kit_cartao_info()`: o jogo sabe se o cartão foi trocado e nunca grava a imagem de um cartão em outro. | PS2 (SOTN; Tekken V61: save/load) |
| C8 | Tekken V60 | `ps1/spu.c` | `#if` com nome não definido vale 0 sem aviso: o canal da SPU2 nunca ligava (sem efeitos e vozes). Camada PS1 compila com `-Werror=undef`. | PS2 |
| C9 | 0.3.3 | `src/cartao.c` | `mcRename` devolve -1 com o `rom0:MCSERV`: gravação segura por `~NOME` inteiro, apaga e grava `NOME`, apaga o `~`. | PS2 |
| C10 | 0.3.2 | `iop/audsrv/ps1spu.c` | Memória do PS1 na SPU2 com lixo no console (o PCSX2 zera): zerada no início. ENVX de voz recém-ligada lido como 0 (o IOP lê logo depois do KON). | PS2 |
| C11 | 0.2.1 | vários | Achados da revisão do SOTN: log que se perdia com o buffer cheio, `host:` reconhecido pelo `:`, prazos no reset do IOP e no bind do RPC, bloco do reamostrador que passava do fim da fila. | PCSX2 |

Detalhes de cada versão: `CHANGELOG.md`. Histórico anterior ao kit: catálogo de erros do Tekken 3.

## 3. Armadilhas (o PCSX2 perdoa, o console não)

- **Rede do PS2LINK tem poucos sockets livres** (0.7.0, PS2): o `rgmon.irx` com dois sockets não abria o
  segundo; ficou com um socket e uma linha (`select` de 50 ms).
- **`dma_channel_fast_waits` em mais de um canal trava** (03/12, demo do rg_vu1 no PS2): o
  `dma_wait_fast()` só volta quando TODOS os canais marcados terminaram. Marcar só o GIF.
- **Contadores de desempenho no PCSX2**: falhas de cache não contam (ficam 0); medir no console.
- **Textura repetida por mais de 2047 texels num triângulo "risca" no PS2 real** (regra do port do Serious Sam,
  estudo de 15/12; o PCSX2 desenha certo): dividir o triângulo e recentralizar a UV (voltas inteiras da textura)
  ao montar. Feito no conversor de mapas do Skies (17/12, `mapa_ps2.py`, `divide_uv`: 18 e 16 triângulos
  divididos nos mapas A008A e A034H, imagem do PC igual). Não confirmado no console por nós ainda.
- **A bancada (ELF pelo `host:` do ps2link) não carrega o fileXio** (23/12, Crash Collection): `kit_arm_preparar`
  mantém o IOP e o disco é lido por `fread` do stdio, que sempre espera. Tudo o que depende do fileXio (leitura
  sem esperar, pendrive) NÃO é exercitado lá, e tempo de leitura de disco da bancada não vale para o pendrive.
  Forçar o USB (`forcar_usb`) reinicia o IOP e derruba o ps2link: sem log, e só serve com um pendrive com o jogo
  no PS2 da bancada (em 23/12 não havia: tela "JOGO NÃO ENCONTRADO").
- **Timer 1 livre para o perfil** (0.24.0): o `kit/perfil.h` usa o timer 1 e a INTC_TIM1. A ps2sdk usa o
  timer 2/3 para os alarmes; port que usar o timer 1 não pode ligar o perfil.

- **O GCC do EE trunca os literais float em vez de arredondar para o mais próximo** (Skies of Arcadia, 23/12, PCSX2;
  é do compilador, vale no console também): `0.2f` vira 0x3e4ccccc (no PC e nos outros consoles, 0x3e4ccccd) e
  `1.17549435e-38f` (FLT_MIN) vira 0x007fffff, que o EE trata como zero. Quebra comparação exata com valor vindo de
  arquivo e sentinela do tipo FLT_MIN. Escreva o literal um pouco acima do valor exato (`1.1754944e-38f`,
  `0.100000002f`) ou monte pelos bits. Em decomp, procure `== 0.` / `!= 0.` e FLT_MIN logo no começo.

- **Heap até o topo da RAM apaga o PS2LINK e o EE para** (Skies of Arcadia, 23/12, PS2 real; no PCSX2 não acontece):
  com `_heap_size = -1` (padrão do linkfile da ps2sdk) o malloc vai até a pilha, no fim dos 32 MB, mas o PS2LINK da
  bancada (`linkfile.loadhigh`) mora de 0x01EE8000 ao fim. Port que enche a RAM trava sempre no mesmo ponto e nem o
  `ps2client dumpreg` responde. Correção: copiar o linkfile trocando `PROVIDE(_heap_size = -1)` por
  `_heap_size = 0x01ee8000 - _end` (o `-defsym` não vence o PROVIDE) e conferir com `nm`. A pilha padrão (128 KB no topo)
  continua em cima da área do PS2LINK e não deu problema no Skies até o quadro 5700. Vale só para teste por `host:`.

- Memória do GS e da SPU2 vêm com lixo no console (o PCSX2 zera): zerar no início.
- Arredondamento de UV em sprite no GS: amostrar no centro do texel.
- IRX/ELF desalinhado roda no PCSX2 e não no console.
- Teste que passa pelo caminho de verdade (autoteste) tem de devolver o estado ao terminar (C1).
- Número de desempenho só do console: no PCSX2 serve para comparar versões entre si.
