# Castlevania: Symphony of the Night PS2 — Retrogames

Port nativo de **Castlevania: Symphony of the Night** (PS1, versão americana SLUS-00067) para
o PlayStation 2, sem emulador: o jogo em C da decompilação
[sotn-decomp](https://github.com/Xeeynamo/sotn-decomp) (AGPL-3.0), com as bibliotecas do PS1
reescritas pela [PsyZ](https://github.com/Xeeynamo/psyz) (MPL-2.0), é compilado para o EE do PS2 e
desenhado pelo GS.

Projeto gratuito, feito por fãs, pela Retrogames Patos de Minas. **O jogo não vem junto:** é
preciso a sua cópia americana em `.bin`/`.cue` (as duas faixas).

- **Site, como jogar e o Criador:** <https://portretrogames.github.io/castlevaniasotnps2/>
- **Baixar:** [Releases](https://github.com/portretrogames/castlevaniasotnps2/releases)
- **Reportar erro:** [Issues](https://github.com/portretrogames/castlevaniasotnps2/issues/new?template=erro.yml)

## Situação (beta)

O jogo inteiro roda no PS2 a 60 quadros por segundo: os dois castelos, todos os chefes e todas
as armas, com a música do CD, os efeitos, os vídeos e o save no Memory Card do PS2 (pasta
`SOTNPS2`, ícone 3D próprio). Trapaças GameShark com L2+R2+SELECT (`TRAPACAS.TXT`). Abre pelo
OPL (pasta `APPS` ou ISO) e pelo wLaunchELF.

Tela AJUSTES no começo (kit): 240p ou 480p, 4:3 ou 16:9 (faixas pretas, no 480p), idioma das
telas e trapaças; modo novo pergunta "a imagem apareceu?" e tudo fica em `AJUSTES.TXT` (na ISO, no
Memory Card).

Em português do Brasil (beta): menus, itens, descrições, inimigos, loja e falas. Escolha a edição no
Criador ou baixe o pacote `PT-BR` nas Releases; o save é o mesmo do inglês. Como funciona:
[docs/TRADUCAO.md](docs/TRADUCAO.md).

## Como compilar

Precisa do [ps2dev](https://github.com/ps2dev/ps2dev) (em `~/ps2dev/ps2dev`), Python 3, Ninja,
CMake e a sua cópia do disco em `../ROM/`.

```sh
git clone https://github.com/Xeeynamo/sotn-decomp referencia/sotn-decomp
git -C referencia/sotn-decomp checkout 32a9a3fcf20f9d936da101053202c8645d922d57
git -C referencia/sotn-decomp submodule update --init tools/psyz   # PsyZ 35c673e
bash ferramentas/pc_compilar.sh console   # uma vez: extrai o disco e os dados (splat)
bash ferramentas/ps2_compilar.sh          # ps2/teste/sotn.elf (LOG=1: sotn_log.elf)
./check.sh                                # build limpo e conferência do git
```

As mudanças no sotn-decomp e na PsyZ ficam em `ps2/patches/` (o build aplica). As funções que
o sotn-decomp ainda deixa em assembly são traduzidas para C no build
(`ps2/ferramentas/recomp/`), a partir do seu disco; nada do jogo vai para o git.

Pacotes: `bash ferramentas/ps2_release.sh` monta em `../RELEASE/<versão>/` o zip para jogar,
o zip de depuração e o `Criar_CastlevaniaSOTN_PS2.html`; `--publicar` cria a release.

## Site e fotos

O site é a pasta `site/`, publicada pelo `.github/workflows/pages.yml` a cada mudança em `site/`
e a cada release (o criador da release mais nova vira `criador.html` do site).

As fotos da galeria são as imagens da pasta `site/fotos/`: a ordem é a do número da frente do
nome e a legenda é o resto do nome (`03 Biblioteca.png`). A primeira vai também no topo da
página. Para trocar as fotos, escolha um dos jeitos:

- **Pelo GitHub (sem instalar nada):** abra a pasta `site/fotos`, *Add file → Upload files*,
  arraste as imagens já com o nome certo e confirme. Para tirar uma, abra o arquivo e apague.
- **Pelo PC:** `bash site/novas_fotos.sh imagem.png "Legenda" --enviar` (ajusta o tamanho —
  quadro do PS1, foto do PCSX2 ou foto de celular —, numera, faz o commit só das fotos e envia).
  `--ver` mostra a página no navegador antes.

Em 1 ou 2 minutos o site se atualiza sozinho.

## Pastas

- `ps2/psyz_ps2/` — camada do PS2: vídeo no GS (`gs_render.c`, `ps2_tela.c`), som, disco
  (`.cue`/`.bin` e ISO), Memory Card, telas do kit, trapaças, log e vigia.
- `ps2/ferramentas/` — recompilador do assembly, mapa das trapaças, ícone do Memory Card.
- `ps2/patches/` — mudanças no sotn-decomp e na PsyZ. `ps2/criador/` — o Criador.
- `ferramentas/` — compilar, pacotes, release, bancada de testes.
- `kit/` — cópia do `ps2-port-kit` da Retrogames (base comum dos ports).
- `docs/` — notas técnicas. Regras para quem mexe no código: `CLAUDE.md`.

## Créditos e licença

- Port: Retrogames Patos de Minas (Guilherme Soti), com o Claude.
- [sotn-decomp](https://github.com/Xeeynamo/sotn-decomp) — Xeeynamo e a comunidade (AGPL-3.0).
- [PsyZ](https://github.com/Xeeynamo/psyz) — MPL-2.0 (bibliotecas) e MIT. PS2SDK, gsKit, audsrv, ps2-packer e ps2dev.

O port é distribuído sob a **AGPL-3.0** (`LICENSE`); terceiros em `THIRD-PARTY-NOTICES.txt`.
Castlevania: Symphony of the Night © 1997 Konami: o disco e os conteúdos do jogo não fazem parte
deste projeto. Gratuito; proibido vender.
