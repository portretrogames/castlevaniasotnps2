/* Criador Castlevania SOTN PS2 — a parte do jogo (criador comum do ps2-port-kit 0.13).
 * Reconhece a imagem do disco do usuário, confere se é o Castlevania: Symphony of the Night americano
 * (SLUS-00067) e devolve os arquivos no padrão do port: disk1.bin (faixa 1), disk1_2.bin (faixa 2) e um
 * disk1.cue escrito aqui (sempre com esses nomes). O resto (pasta APPS/SOTN, ISO para o OPL, ZIP,
 * gravar no pendrive) é do kit: kit/ferramentas/criador (nucleo.js + modelo.html; criar.js no PC).
 * Na ISO os nomes ficam DISK1.CUE;1, DISK1.BIN;1, DISK1_2.BIN;1: o runtime (ps2_main.c, Ps2_CaminhoCd)
 * procura assim quando o ELF roda do cdrom0:.
 * Usa CriadorNucleo (no navegador vem antes deste arquivo; no Node o criar.js e os testes põem em
 * globalThis). Os arquivos grandes nunca são copiados inteiros para a memória. */
const JogoCriador = (() => {
  'use strict';
  const N = () => CriadorNucleo;

  /* Faixas da imagem redump (testada no console): faixa 1 de dados (modo 2) e faixa 2 de áudio, que
     começa com a pausa de 2 s (150 setores, INDEX 00). */
  const SETOR = 2352;
  const T1 = 229020, T2 = 18995;
  const T1_BYTES = T1 * SETOR, T2_BYTES = T2 * SETOR;
  const TUDO_BYTES = T1_BYTES + T2_BYTES;   /* imagem num .bin só */
  const T1_CRC = 0x05BE47B2, T2_CRC = 0x70EFB5C6;
  const EXE = 'SLUS_000.67';
  const NOME_F1 = 'disk1.bin', NOME_F2 = 'disk1_2.bin', NOME_CUE = 'disk1.cue';   /* = DISCO (ps2_main.c) */
  const dec = new TextDecoder();

  /* O .cue do port, sempre o mesmo (o do usuário pode ter outros nomes ou vir de um .bin só) */
  const CUE = 'FILE "' + NOME_F1 + '" BINARY\r\n  TRACK 01 MODE2/2352\r\n    INDEX 01 00:00:00\r\n' +
              'FILE "' + NOME_F2 + '" BINARY\r\n  TRACK 02 AUDIO\r\n    INDEX 00 00:00:00\r\n    INDEX 01 00:02:00\r\n';

  class ErroDisco extends Error {
    constructor(codigo, detalhe) { super(codigo); this.codigo = codigo; Object.assign(this, detalhe || {}); }
  }

  /* Reconhece pelo tamanho: faixa 1, faixa 2 ou a imagem inteira num .bin só. */
  function classificar(arquivos) {
    const c1 = [], c2 = [];
    const ignorados = [], desconhecidos = [];
    for (const a of arquivos) {
      const nome = a.name || '';
      if (/\.cue$/i.test(nome)) { ignorados.push({ nome, motivo: 'cue' }); continue; }
      if (/\.(iso|img|mdf|ecm|chd|pbp|7z|zip|rar)$/i.test(nome)) { desconhecidos.push({ nome, tamanho: a.size, motivo: 'formato' }); continue; }
      if (a.size === T1_BYTES) c1.push(N().pedaco(a, 0, T1_BYTES));
      else if (a.size === T2_BYTES) c2.push(N().pedaco(a, 0, T2_BYTES));
      else if (a.size === TUDO_BYTES) {
        c1.push(N().pedaco(a, 0, T1_BYTES));
        c2.push(N().pedaco(a, T1_BYTES, TUDO_BYTES));
      } else desconhecidos.push({ nome, tamanho: a.size, motivo: 'tamanho' });
    }
    if (c1.length > 1 || c2.length > 1)
      throw new ErroDisco('VARIAS_IMAGENS', { nomes: [...new Set([...c1, ...c2].map((p) => p.nome))] });
    if (!c1.length) throw new ErroDisco('SEM_FAIXA1', { desconhecidos });
    /* a faixa 2 entra no .cue: sem ela o jogo não acha a faixa de áudio que o disco declara */
    if (!c2.length) throw new ErroDisco('SEM_FAIXA2', { desconhecidos });
    return { f1: c1[0], f2: c2[0], ignorados, desconhecidos };
  }

  /* SYSTEM.CNF da faixa 1 (ISO9660 em setores de 2352 bytes, modo 2: dados a partir do byte 24) */
  const u32 = (d, i) => (d[i] | (d[i + 1] << 8) | (d[i + 2] << 16) | (d[i + 3] << 24)) >>> 0;
  const dadosSetor = async (p, lba, n) => {
    n = n || 1;
    const bruto = await N().ler(p, lba * SETOR, n * SETOR);
    const s = new Uint8Array(n * 2048);
    for (let k = 0; k < n; k++) s.set(bruto.subarray(k * SETOR + 24, k * SETOR + 24 + 2048), k * 2048);
    return s;
  };
  async function conferirJogo(f1) {
    const pvd = await dadosSetor(f1, 16);
    if (pvd[0] !== 1 || dec.decode(pvd.subarray(1, 6)) !== 'CD001') throw new ErroDisco('NAO_E_DISCO');
    const raizLba = u32(pvd, 156 + 2), raizTam = u32(pvd, 156 + 10);
    const raiz = await dadosSetor(f1, raizLba, Math.min(8, Math.ceil(raizTam / 2048)));
    let cnf = null;
    for (let o = 0; o < raiz.length;) {
      const len = raiz[o];
      if (!len) { o = (Math.floor(o / 2048) + 1) * 2048; continue; }
      const nlen = raiz[o + 32];
      const nome = dec.decode(raiz.subarray(o + 33, o + 33 + nlen)).toUpperCase();
      if (nome === 'SYSTEM.CNF;1' || nome === 'SYSTEM.CNF') { cnf = { lba: u32(raiz, o + 2), tam: u32(raiz, o + 10) }; break; }
      o += len;
    }
    if (!cnf) throw new ErroDisco('NAO_E_PS1');
    const texto = dec.decode((await dadosSetor(f1, cnf.lba)).subarray(0, Math.min(cnf.tam, 2048)));
    const boot = (texto.match(/BOOT\s*=\s*cdrom:\\?([^;\s]+)/i) || [])[1] || '';
    if (boot.split('\\').pop().toUpperCase() !== EXE) throw new ErroDisco('OUTRO_JOGO', { boot: boot || '?' });
    return { boot };
  }

  const esc0 = (s) => String(s).replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));

  async function conferir(arquivos, progresso) {
    const c = classificar(arquivos);
    const jogo = await conferirJogo(c.f1);
    const total = c.f1.tamanho + c.f2.tamanho;
    const crc1 = await N().crcPedaco(c.f1, (f) => progresso && progresso('Conferindo a faixa 1', f / total));
    const crc2 = await N().crcPedaco(c.f2, (f) => progresso && progresso('Conferindo a faixa 2', (c.f1.tamanho + f) / total));
    const r = { ...c, jogo, crc1, crc1Ok: crc1 === T1_CRC, crc2, crc2Ok: crc2 === T2_CRC };
    const h = N().hex8;
    const cue = new TextEncoder().encode(CUE);
    r.arquivos = [
      { nome: NOME_F1, pedaco: c.f1, crc: crc1 },
      { nome: NOME_F2, pedaco: c.f2, crc: crc2 },
      { nome: NOME_CUE, dados: cue, crc: N().crc32(cue) },
    ];
    r.itens = [
      { classe: 'ok', html: `Castlevania: Symphony of the Night americano (<code>${esc0(jogo.boot)}</code>)` },
      r.crc1Ok ? { classe: 'ok', html: `Faixa 1 (dados): ${esc0(c.f1.nome)} · conferida, igual à cópia testada no console` }
               : { classe: 'warn', html: `Faixa 1 (dados): ${esc0(c.f1.nome)} · CRC ${h(crc1)} diferente da cópia testada (${h(T1_CRC)}). Pode funcionar, mas essa cópia não foi testada; se der erro, tente outra imagem do seu disco.` },
      r.crc2Ok ? { classe: 'ok', html: `Faixa 2 (áudio): ${esc0(c.f2.nome)} · conferida` }
               : { classe: 'warn', html: `Faixa 2 (áudio): ${esc0(c.f2.nome)} · CRC ${h(crc2)} diferente da cópia testada (${h(T2_CRC)})` },
    ];
    return r;
  }

  const mb = (n) => (n / 1048576).toFixed(0) + ' MB';
  function explicaErro(e, esc) {
    esc = esc || esc0;
    const lista = (d) => (d || []).map((x) => `<li><code>${esc(x.nome)}</code>: ${x.motivo === 'formato'
      ? 'formato não aceito (use .bin/.cue; extraia .zip/.7z antes; .iso, .chd, .pbp e .ecm não servem)'
      : 'tamanho diferente do Castlevania americano (' + mb(x.tamanho) + '): pode ser outra versão (europeia, japonesa) ou uma imagem incompleta'}</li>`).join('');
    if (e.codigo === 'SEM_FAIXA1') {
      const l = lista(e.desconhecidos);
      return 'Não achei a faixa 1 do Castlevania: Symphony of the Night americano entre os arquivos escolhidos.' +
        (l ? `<ul>${l}</ul>` : ' ') + 'A faixa 1 tem exatamente ' + T1_BYTES.toLocaleString('pt-BR') + ' bytes.';
    }
    if (e.codigo === 'SEM_FAIXA2') {
      const l = lista(e.desconhecidos);
      return 'Achei a faixa 1, mas falta a faixa 2 (áudio, ' + T2_BYTES.toLocaleString('pt-BR') +
        ' bytes). Selecione os dois .bin juntos.' + (l ? `<ul>${l}</ul>` : '');
    }
    if (e.codigo === 'VARIAS_IMAGENS') return 'Há arquivos de mais de uma imagem do disco na seleção (' +
      e.nomes.map((n) => `<code>${esc(n)}</code>`).join(', ') + '). Escolha os arquivos de uma imagem só.';
    if (e.codigo === 'NAO_E_DISCO' || e.codigo === 'NAO_E_PS1') return 'O arquivo tem o tamanho certo, mas não parece uma imagem de disco de PS1. Confira se é a imagem .bin original.';
    if (e.codigo === 'OUTRO_JOGO') return `Esta imagem é de outro jogo (executável <code>${esc(e.boot)}</code>). O port precisa do Castlevania: Symphony of the Night americano (<code>SLUS_000.67</code>).`;
    return 'Não consegui ler os arquivos: ' + esc(e.message || e);
  }

  const textoEscolha = 'Castlevania: Symphony of the Night americano (SLUS-00067) em <code>.bin</code>/<code>.cue</code>: ' +
    'as duas faixas (selecione os dois <code>.bin</code> juntos) ou a imagem num <code>.bin</code> só. ' +
    'Arquivos <code>.zip</code>/<code>.7z</code> precisam ser extraídos antes.';

  return { conferir, explicaErro, textoEscolha, aceitar: '.bin,.cue,.BIN,.CUE',
           SETOR, T1, T2, T1_BYTES, T2_BYTES, TUDO_BYTES, T1_CRC, T2_CRC, EXE, NOME_F1, NOME_F2, NOME_CUE, CUE,
           ErroDisco, classificar, conferirJogo };
})();

if (typeof module !== 'undefined') module.exports = JogoCriador;
