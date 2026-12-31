# Tradução PT-BR do SOTN (plano, 05/12/2026)

Pedido do Guilherme (05/12): "vamos traduzir o castlevania". Decisões de 21/11 continuam: **tradução própria do
port** (feita pelo Claude); a do NEODAN (`TRADUÇÃO E DUBLAGEM/SLUS_000.67 [08-12-26].ppf`) só para consultar
termos, sem copiar texto; os **diálogos combinam com o que a Nameless Fandub fala** (quem joga com o disco dublado
ouve e lê a mesma coisa). O teste de vozes sintéticas (05/12) foi descartado pelo Guilherme ("ficou ruim").

## Onde está o texto (US, contado no sotn-decomp em 05/12)

| Onde | Textos | Letras |
|---|---:|---:|
| `src/config_us.h` (menus, status, relíquias, magias, mapas...) | 267 | 2.636 |
| `assets/dra/us/equipment.yaml` (armas, escudos, armaduras: nome + descrição) | 434 | 5.838 |
| `assets/dra/us/accessories.yaml` | 180 | 3.025 |
| `assets/dra/us/enemydefs.yaml` (nomes do bestiário) | 400 | 1.835 |
| cenas: `assets/st|boss/*/cutscene_script_psx.yaml` (`TEXT`) | 217 | 2.772 |
| cenas: `assets/st|boss/*/cutscene_data*.yaml` | 140 | 1.777 |
| créditos e finais (`assets/st/sel/...`) | 242 | 3.146 |
| C dos chefes/estágios (`_S("...")`: itens pegos, diálogos dos chefes, lojas, áreas) | 839 | 3.771 |
| **Total aproximado** | **~2.700** | **~25.000** |

Fora daí: as falas dos overlays ainda em assembly (bo2, bo6, rbo2, rbo6) saem do `.s` do splat pelo
`cenas.py` (ver "3ª parte" abaixo), e as **imagens com texto** dos
`BIN/F_*.BIN` (título, menus) — o port lê do disco, a troca é em memória quando o arquivo é lido.

## Fontes e acentos (o problema principal)

- **Fonte 8x8** (diálogos das cenas, menus, nomes): está na VRAM em x 896–927, y 240–367 (16 x 16 células,
  código = byte do texto). Vem do `BIN/F_GAME.BIN` (bloco 24 do `LoadStageTileset`). Só tem ASCII; os códigos
  0x80–0xFF são kana/kanji da versão japonesa. **Sem acento.** Plano: trocar ~20 células de kana (não usadas
  no texto americano — conferir com a tabela do `tools/sotn_str`) por á à â ã é ê í ó ô õ ú ç (e as
  maiúsculas que couberem), aplicando a troca na memória quando o `F_GAME.BIN` é lido (`ps2_iso.c`). O texto
  traduzido usa esses códigos.
  **Feito (05/12):** `ps2/psyz_ps2/ps2_fonte_pt.c` desenha 27 letras nas células 0xB1–0xCB (hiragana, sem uso
  no texto americano) quando o jogo carrega o bloco da fonte (LoadImage 896,256 32x128; confere a célula 'A'
  antes). Tabela única, na ordem: `áàâãéêíóôõúçüÁÀÂÃÉÊÍÓÔÕÚÇºª` → 0xB1… Ela está repetida no sotn_str (patch,
  `fn pt_index`: os `_S("...")` do C) e em `ferramentas/traducao/pt8x8.py` (cenas: byte = célula + 0x20).
  Conferido no PCSX2 com a tela de status ("NÍVEL", "SITUAÇÃO", "CORAÇÃO"): as letras aparecem. As maiúsculas
  acentuadas têm o corpo de 5 linhas (com 7 o acento colava na letra); a cedilha usa a linha 7.
- **Cenas: o script não pode mudar de tamanho no lugar.** No port, `cutscene_script[]` de cada estágio é o
  script **e** os eventos num bloco só (`src/pc/stages/stage_*.c`), registrado pelo endereço do PS1; o
  `SET_EVENTS 0x80182c4a` aponta para os eventos depois do script. Com o texto maior, os eventos andam e a cena
  não começa (teste de 05/12 no st0: Richter entra na sala do trono e nada acontece; o original funciona). Há
  também entradas no meio do bloco (`cutscene_script + 0x129` no rcen, `*_script_ptr1`) e saltos. Solução
  escolhida: o texto PT vira um **script separado** por estágio, e um mapa de posições EN→PT (gerado pelo
  conversor, op por op) leva o ponteiro do script inglês para o mesmo ponto do português no `SetCutsceneScript`
  (e nos saltos). Os eventos continuam os do bloco original. De quebra, isso deixa trocar PT/EN no AJUSTES.
- **Fonte 12x16** (descrições, relíquias, magias, bestiário, mensagens de save): Shift-JIS pela `Krom2RawAdd`
  (no port, a `krom_font` da PsyZ, domínio público). **Feito (07/12):** o sotn_str grava cada letra acentuada
  como 0xF040 + posição na mesma tabela da 8x8 (área do usuário do Shift-JIS, que a ROM não tem); o
  `PtGlifo` (patch em `src/dra/66590.c`) monta a letra da letra sem acento da fonte + o acento (maiúscula:
  tira 2 linhas repetidas para caber). Nesses textos, sinais e números têm de ser os largos (，．’！？１２３):
  o jogo lê qualquer outro byte não-letra como Shift-JIS de 2 bytes.

## Como está (07/12/2026)

`TRADUCAO=1 bash ferramentas/ps2_compilar.sh` faz o jogo em português; sem isso, inglês. Desde a V200
(31/12/2026) a edição em português é publicada como beta: o `ps2_release.sh` monta o pacote `_PT-BR.zip` e o
criador deixa escolher a edição (`ps2/criador/criador.json`, "edicoes"). `ferramentas/traducao/prova_elf.py`
confere que o ELF em português não leva gráfico do jogo.

- **`ps2/traducao/pt-br/textos.tsv`** (~1.150 textos, `inglês<TAB>português`): tudo que está no C — status,
  menus, Sistema, armas/armaduras/acessórios com descrição, bestiário com descrição, relíquias, magias,
  recordes, telas de save/arquivo, nomes das áreas (pares `A|B`, as duas linhas juntas), músicas, loja do
  Bibliotecário. O sotn_str (patch, `SOTN_STR_TRADUCAO`) troca cada literal igual ao inglês antes de
  codificar; as descrições que o sotn-assets gera em `\x..` são decodificadas e comparadas também.
  `ferramentas/traducao/conferir.py` roda antes do build: letra que a fonte não tem é erro; inglês que não
  existe no código aparece como aviso; `--avisos` mostra também o que ficou mais comprido que o inglês.
- **`ps2/traducao/pt-br/cenas.tsv`** (falas, `estágio:inglês<TAB>português`, `|` quebra a linha): os 14
  scripts em C — prólogo, Maria (relógio, laboratório, capela, centro, torre), Bibliotecário, Morte, Shaft,
  Súcubo, barqueiro, finais. `ferramentas/traducao/cenas.py` gera `cena_pt_<estágio>.h` (script traduzido +
  mapa EN→PT op por op) e cada `src/pc/stages|bosses/*.c` registra no `Psyz_ModuleStart`; o `CS_LE()`
  (no lugar de `*g_Dialogue.scriptCur++` nos 15 `cutscene.c`) passa pelo `CutscenePcTraduz`. O script
  inglês fica no jogo (eventos e endereços apontam para ele) — e é o que deixa trocar PT/EN depois.
- Conferido no PCSX2: status, Equipar (nomes e descrição), Relíquias, todos os acentos 12x16, prólogo
  inteiro (e a luta começa depois).

**Feito em 07/12 (2ª parte):** texto do prólogo que sobe na tela (`ps2/traducao/pt-br/prologo.txt` →
`prologo_pt.h`, linhas recentralizadas; aparece depois da luta Richter x Drácula) e títulos dos créditos
(`cred:` no `cenas.tsv` → `creditos_pt.h`, troca o vetor `cutscene_credits`; os nomes ficam). Mensagens da
tela de arquivos encurtadas (a caixa corta: "Escolha o jogo a carreg" no PCSX2). Ainda não vistos na tela:
prólogo e créditos (o bot não vence o Drácula/ não chega ao fim).

**Feito em 07/12 (3ª parte, commit 2ad5bf7):** falas dos chefes que ainda são assembly. O `cenas.py` aceita
`"arquivo.s:rótulo"` no `CENAS`: lê os bytes do rótulo no `.s` do splat, separa ops (tamanhos do
`include/cutscene.h`) e texto (0x20–0x7E fora dos argumentos) e para no fim seguido de zero (o rótulo do
splat às vezes junta outros dados: rbo6 `cutscene_3`). bo6 (Richter: `cutscene_script_0..2`) e rbo6 (Drácula
final: `cutscene_1/3`) têm o leitor em C (`CS_LE`): o `entrada_<ov>.c` que o `recomp.py` gera inclui o
`cena_pt_<ov>.h` e chama `CENA_PT_REGISTRA()`. bo2 (Coliseu, Richter) e rbo2 (Morte) têm o leitor em
assembly (lê os bytes sem o mapa): a ponte `rc_ponte_SetCutsceneScript` começa no script traduzido, o que só
vale porque esses scripts não saltam dentro de si (o `cenas.py` recusa se saltarem: `SEM_SALTO`). Os outros
overlays em assembly (bo0, bo7, rbo1, rbo8, rno4) não têm fala. Visto no PCSX2: Richter (bo6, save 14) e
Coliseu (bo2, save 07); rbo2 (save 16) não mostrou a conversa (já vista no save?) e rbo6 precisa vencer o
Shaft.

**Feito em 31/12 (V200): todo texto é medido contra a caixa dele.** O `conferir.py` faz a mesma conta do jogo com
a fonte 12x16 do port (~10% mais larga que a da BIOS) e **dá erro no build** se não couber. Limites em pontos:
relíquia 120 (nome, sem o espaço do começo do inglês), magia 148, descrição no menu 288, tela de arquivos 208,
descrição na loja 232, ficha do inimigo 216 por linha (duas linhas). 8x8 em letras: `LETRAS`/`LETRAS_SECAO`.
- Ficha do inimigo (`FichaTexto`, `src/st/lib/e_shop.c`, PT e EN): a "página" é uma cópia da tela de x=16 a 240
  e o texto começa no 24. O original quebrava aos 210, no meio da palavra (também na V198 em inglês); agora a
  quebra vai para um espaço. Só "Pre−intelligent bloodsucker" (EN) passa 3 pontos mesmo com espaço curto.
- Coluna direita das relíquias (`RELIC_U`, `src/dra/menu.c`, PT e EN): lia a textura 8 pontos antes do texto e
  cortava a ponta ("Merman Statue").
- Menu da loja e "ATT/DEF" são 8x8 lida direto do ASCII: **sem acento** (`MENU_LOJA`: "Dicas", "Trilha").
  GOLD, SOLD OUT e STR/LCK da loja são letras soltas (`CH()`): `#ifdef SOTN_TRADUCAO` no `e_shop.c`.
- Para ver a loja: `estagio.txt` = `lib-loja` + `SAVE nome.MCR` (loja completa e bestiário liberado).

**Feito em 31/12: o ELF em português não leva gráfico do jogo.** O `imagens_pt.h` tinha os pontos prontos das
imagens refeitas com as letras do disco; agora cada imagem é uma **receita** (copiar da VRAM, cor, pontos
desenhados por nós ou com fonte livre) e o `ps2_imagens_pt.c` a monta no PS2 com o que o jogo leu do disco do
jogador: quando uma **fonte** (retângulo de onde se copia) chega inteira, pela soma, as imagens que a usam são
montadas uma vez (32 KB de RAM) e trocadas como antes. No `imagens.py`, todo ponto lido do disco é um `Ponto`
(lembra de onde veio): nunca passar para `int`/`str`, senão ele vai como número para o ELF. O resto desta seção
(onde fica cada imagem, `PRESERVA`, `mostra`) continua valendo.

**Feito em 07/12 (4ª parte, commits 09e6a0c, e63c024, a2a2a95): imagens com texto.**
`ferramentas/traducao/imagens.py` monta a VRAM do PS1 a partir dos `F_*.BIN` do disco (blocos de 32x128 nas
posições do `src/dra/cd.c`), refaz só o retângulo do texto e grava `imagens_pt.h` na pasta do build (soma
FNV-1a do original + os pontos novos; sai do disco do usuário, fica fora do git). No PS2,
`ps2/psyz_ps2/ps2_imagens_pt.c` roda depois de cada LoadImage: se a carga completou um retângulo e a soma
bate, troca (e a área vai ao GS junto). `python3 ferramentas/traducao/imagens.py mostra <pasta>` gera PNGs
antes/depois. Linhas que o jogo recarrega por cima (paleta em 0x200..0x2FF, linha 0xF0) ficam como no disco
(`PRESERVA`). Para achar imagens: "V" no `roteiro.txt` grava a VRAM em `vram_<passo>.bin` (build AUTO_START).
- Título: "PRESS START BUTTON" → "APERTE START", com as letras do próprio título.
- Tela de arquivos: títulos CARREGAR, MUDAR NOME, COPIAR, APAGAR e SEU NOME com as letras góticas 16x16 da
  tela (os enfeitados do original não têm como virar outra palavra); o '?' dessa fonte (nenhum texto usa)
  vira Ã. Os textos 16x16 (`DrawString16x16`: ESCOLHA SEU DESTINO, NOVO JOGO, USADO, VAZIO, SEM CARTÃO) vão
  pelo `textos.tsv` e são centralizados (`X16` no `select.c`, patch); o `conferir.py` confere essas letras.
- Legenda do prólogo: "RETORNO A 1792 / e ao interior da Transilvânia, na Romênia.", escrita com a Lato
  itálica do sistema (o itálico do original tem letras encostadas, não dá para rearranjar). Sem a fonte ou
  sem o Pillow, fica em inglês (aviso no build).
- Conferido no PCSX2: título, menu, tela de cartão ("SEM CARTÃO"), nome, legenda do prólogo.
- Problema antigo, também no inglês: no PCSX2 a legenda do prólogo aparece num retângulo verde (usa a paleta 0
  = 0x200,0xF0; a cópia dela no GS parece velha durante a tela de 24 bits). A conferir no console.

**Feito em 07/12 (5ª parte, commits aa088a8, 3506bea): imagens do `F_GAME.BIN` e menu.**
- Palavras da luta (`EntityGuardText`, tabela `D_800ACFEC` do `7879C.c`): letras 3x5 tiradas da própria faixa
  (B, Q, V, + e - desenhadas), acento = um ponto na linha do contorno. A faixa inteira (u 0x20..0x7F,
  v 0x4A..0x7F de tpage 0x1A) é refeita e os retângulos novos saem em `guarda_pt.h`, que o `7879C.c` (patch)
  usa no lugar da tabela. GUARD e CRITICAL!! ficam no lugar (o `st/entity_damage_display.h` das fases usa as
  coordenadas fixas): DEFESA (E e F de 2 pontos) e CRÍTICO!!; FÍSICO também no lugar. Palavras: DEFESA,
  VENENO, MALDIÇÃO, PEDRA, ERROU!, +SOBE, PROTEÇÃO CONTRA, -CAI, ATAQUE, SORTE, INTELIGÊNCIA, FORÇA, FOGO,
  GELO, RAIO, SAGRADO, TREVAS. A faixa do `F_GAME2.BIN` (Richter) é igual.
- "Now Loading" → "Carregando" (Liberation Serif itálica do sistema). Ainda não visto na tela.
- Chave das relíquias ON/OFF → SIM/NÃO (letras 4 linhas desenhadas; visto no PCSX2).
- ATT → ATQ no status: o menu desenha as letras 12x16 "ＡＴＤＥＦ" na abertura (`func_800F98AC`); com a
  tradução vira "ＡＴＤＥＦＱ" e o ATT usa a 6ª (`menu.c`, patch). Visto no PCSX2.
- Menu: "Relíquia" e "Familiar" (Relíquias/Familiares passavam da caixa).

**Falta:** DEAD STONE (no `F_GAME.BIN`, uso não achado); ver na tela as palavras da luta e o Carregando;
"GAME OVER" (F_GO, letras góticas próprias) fica em inglês; revisão do Guilherme; alinhar com a fandub;
idioma PT/EN no AJUSTES; teste no console.

## Outras traduções (07/12/2026, pedido do Guilherme: "verificar e aproveitar")

- **NEODAN v1.0b** ("Castlevania - Sinfonia da Noite", PO.B.R.E./romhackers.org, 2008, PPF sobre o disco
  US; o PPF está em `TRADUÇÃO E DUBLAGEM/`). Textos sem acento, PV/PM, menus, itens, relíquias, magias,
  falas, finais e créditos. Os textos tirados do PPF estão em `TRADUÇÃO E DUBLAGEM/referencia_neodan.tsv`
  (fora do git). Uso: **consulta** — conferir termos e achar erro; daí vieram "Presa de Vlad", "Pedra do
  pacto" e "Soqueira".
- **Mistura de Bits v3.0** (Rafael Silva, FURT/romhacking.net.br, "Noturno ao Luar"): é sobre o disco
  **japonês** (roteiro traduzido das traduções inglesas de fãs do japonês), não casa com o texto americano
  e não temos o disco JP para aplicar o patch.
- **Nameless Fandub**: só áudio (XA); é a referência das falas (falta transcrever).
- Copiar o texto deles para o port (que é público no GitHub) só com autorização dos autores, com crédito;
  sem isso, só consulta (decisão de 21/11).
