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

Fora daí: os overlays ainda em assembly (rno4, bo0, bo2, bo6, bo7, rbo1, rbo2, rbo6, rbo8) trazem os textos
deles no `.s` gerado do disco (o recompilador precisa de uma tabela de troca), e as **imagens com texto** dos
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
- **Fonte 12x16** (descrições de itens no menu, "obteve X" ao pegar item): Shift-JIS pela `Krom2RawAdd` (BIOS;
  no port, a `krom_font` da PsyZ). Códigos fora da tabela voltam -1 e o DRA procura em `g_CustomGlyphs`
  (`src/dra/66590.c`, glifos 16x15). Plano: acrescentar os acentos ali (patch do DRA) com códigos próprios
  (ex. 0xEB40…), desenhados a partir das letras da própria `krom_font`.
- Um conversor (`ps2/ferramentas/traducao/`) transforma o texto PT (UTF-8) nos bytes certos de cada fonte.

## Como entra no build

- `ps2/traducao/pt-br/`: as versões traduzidas dos YAML/tabelas (só o que muda), com o inglês ao lado para
  revisão. O `ps2_compilar.sh` aplica por cima dos assets extraídos antes do `sotn-assets build`.
- Idioma em AJUSTES (hoje "só as telas"): o objetivo é PT/EN no mesmo ELF. Tabelas do DRA (menus, itens) dá
  para trocar por ponteiro no começo; as cenas ficam nos overlays — decidir na fase 1 (compilar os overlays duas
  vezes ou guardar os dois scripts e escolher pelo idioma).

## Fases

1. **Infra:** fontes com acento (8x8 e 12x16), conversor, aplicação no build, idioma. **Prova:** o prólogo
   (Richter x Drácula) e os menus de status em português, com acentos, no PS2 de verdade.
2. **Glossário** (relíquias, magias, áreas, chefes, termos do menu) — revisado pelo Guilherme antes do grosso.
3. **Lotes:** menus/status → itens/equipamentos/acessórios → relíquias/magias → bestiário → diálogos (todas as
   cenas, com a fala da fandub ao lado) → lojas, salas de save, mapa/áreas → finais e créditos.
4. Imagens com texto (`F_*.BIN`), textos dos overlays em assembly, revisão geral no console.
