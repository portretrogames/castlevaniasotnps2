/* Testes da parte do SOTN no criador comum (node ps2/criador/testar_jogo.js [pasta_do_disco]).
 * Com a pasta do disco (as faixas redump), confere o jogo de verdade; sem ela, só os testes sintéticos.
 * O núcleo (ZIP, ISO, pasta) tem os testes dele no kit: kit/ferramentas/criador/testar.js. */
'use strict';
const fs = require('fs'), path = require('path'), os = require('os'), { execFileSync } = require('child_process');
const K = require('../../kit/ferramentas/criador/nucleo.js');
globalThis.CriadorNucleo = K;
const N = require('./jogo.js');
const CFG = JSON.parse(fs.readFileSync(path.join(__dirname, 'criador.json'), 'utf8'));
let falhas = 0;
const ok = (cond, msg) => { if (!cond) { falhas++; console.log('FALHOU: ' + msg); } };
const comNome = (blob, name) => ({ name, size: blob.size, slice: (a, b) => blob.slice(a, b) });

/* Disco sintético no formato da faixa 1: PVD no setor 16, raiz no 18, SYSTEM.CNF no 19 */
function discoSintetico(cnf) {
  const S = 2352, d = new Uint8Array(24 * S);
  const dados = (lba) => d.subarray(lba * S + 24, lba * S + 24 + 2048);
  const u32 = (b, o, v) => { b[o] = v & 255; b[o + 1] = (v >> 8) & 255; b[o + 2] = (v >> 16) & 255; b[o + 3] = (v >>> 24) & 255; };
  const pvd = dados(16);
  pvd[0] = 1; pvd.set(Buffer.from('CD001'), 1); pvd[6] = 1;
  u32(pvd, 156 + 2, 18); u32(pvd, 156 + 10, 2048);
  const raiz = dados(18);
  let o = 0;
  const reg = (nome, lba, tam) => {
    const n = Buffer.from(nome), len = 33 + n.length + (n.length % 2 ? 0 : 1);
    raiz[o] = len; u32(raiz, o + 2, lba); u32(raiz, o + 10, tam); raiz[o + 32] = n.length; raiz.set(n, o + 33); o += len;
  };
  reg('\0', 18, 2048); reg('\x01', 18, 2048);
  if (cnf) { const t = Buffer.from(cnf); reg('SYSTEM.CNF;1', 19, t.length); dados(19).set(t); }
  return { arq: new Blob([d]), ini: 0, fim: d.length, tamanho: d.length, nome: 'sintetico.bin' };
}

(async () => {
  // 1. reconhecimento pelo tamanho
  const fake = (name, size) => ({ name, size, slice: () => new Blob([]) });
  let c = N.classificar([fake('a.cue', 300), fake('t1.bin', N.T1_BYTES), fake('t2.bin', N.T2_BYTES)]);
  ok(c.f1.tamanho === N.T1_BYTES && c.f2.tamanho === N.T2_BYTES && c.ignorados.length === 1, 'faixas separadas');
  c = N.classificar([fake('tudo.bin', N.TUDO_BYTES)]);
  ok(c.f1.ini === 0 && c.f1.fim === N.T1_BYTES && c.f2.ini === N.T1_BYTES && c.f2.fim === N.TUDO_BYTES, 'um .bin só');
  const erro = (arqs, codigo, msg) => {
    try { N.classificar(arqs); ok(false, msg + ' devia falhar'); } catch (e) { ok(e.codigo === codigo, msg + ' (' + e.codigo + ')'); return e; }
  };
  ok(erro([fake('jogo.chd', 300e6)], 'SEM_FAIXA1', 'CHD').desconhecidos[0].motivo === 'formato', 'CHD: motivo formato');
  erro([fake('outro.bin', 123456)], 'SEM_FAIXA1', 'tamanho errado');
  erro([fake('t1.bin', N.T1_BYTES)], 'SEM_FAIXA2', 'só a faixa 1');
  erro([fake('a.bin', N.T1_BYTES), fake('tudo.bin', N.TUDO_BYTES)], 'VARIAS_IMAGENS', 'duas imagens');

  // 1b. SYSTEM.CNF
  ok(/SLUS_000\.67$/.test((await N.conferirJogo(discoSintetico('BOOT = cdrom:\\SLUS_000.67;1\r\nTCB = 4\r\n'))).boot), 'sintético válido');
  try { await N.conferirJogo(discoSintetico('BOOT = cdrom:\\SLUS_004.02;1\r\n')); ok(false, 'outro jogo devia falhar'); }
  catch (e) { ok(e.codigo === 'OUTRO_JOGO', 'outro jogo recusado'); }
  try { await N.conferirJogo(discoSintetico(null)); ok(false, 'sem SYSTEM.CNF devia falhar'); }
  catch (e) { ok(e.codigo === 'NAO_E_PS1', 'sem SYSTEM.CNF recusado'); }

  // 2. o .cue escrito: os nomes que o runtime procura (ps2_main.c DISCO) e a pausa da faixa 2
  const main = fs.readFileSync(path.join(__dirname, '../psyz_ps2/ps2_main.c'), 'utf8');
  ok(main.includes('#define DISCO "' + N.NOME_CUE + '"') && main.includes('DISK1.CUE;1'), 'nome do .cue igual ao do ps2_main.c');
  ok(main.includes('"mass:/APPS/' + CFG.pasta + '/"'), 'pasta APPS igual à do ps2_main.c');
  ok(N.CUE.includes('"' + N.NOME_F1 + '"') && N.CUE.includes('"' + N.NOME_F2 + '"') && N.CUE.includes('INDEX 01 00:02:00'), '.cue com as faixas');

  // 3. pasta, ISO e ZIP pelo núcleo do kit com o criador.json do SOTN
  const elf = new Uint8Array([0x7F, 0x45, 0x4C, 0x46, 1, 2, 3]);
  const d1 = new Uint8Array(5000).map((_, i) => i & 255);
  const pd = (a, b) => ({ arq: new Blob([d1]), ini: a, fim: b, tamanho: b - a, nome: 'x' });
  const cue = new TextEncoder().encode(N.CUE);
  const jogo = { arquivos: [{ nome: N.NOME_F1, pedaco: pd(0, 3000), crc: K.crc32(d1.subarray(0, 3000)) },
                            { nome: N.NOME_F2, pedaco: pd(3000, 5000), crc: K.crc32(d1.subarray(3000)) },
                            { nome: N.NOME_CUE, dados: cue, crc: K.crc32(cue) }] };
  const lista = K.arquivosParaGravar({ cfg: CFG, modo: 'app', elf, leiaMe: 'oi', jogo });
  ok(lista.map((a) => a.caminho).join(',') ===
     'APPS/SOTN/disk1.bin,APPS/SOTN/disk1_2.bin,APPS/SOTN/disk1.cue,APPS/SOTN/sotn.elf,APPS/SOTN/title.cfg,APPS/SOTN/LEIA-ME.txt', 'pasta APPS');
  const isoL = K.arquivosParaGravar({ cfg: CFG, modo: 'iso', elf, jogo, quando: new Date('2026-12-04T12:00:00Z') });
  ok(isoL.length === 1 && isoL[0].caminho === 'CD/SOTN_000.01.Castlevania SOTN (port nativo).iso', 'ISO em CD/');
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'criador_sotn_'));
  try {
    const iso = path.join(tmp, 't.iso');
    fs.writeFileSync(iso, Buffer.from(await isoL[0].blob.arrayBuffer()));
    // lida de volta pelo pycdlib (o mesmo que o testar.js do kit usa)
    const py = 'import sys,io,pycdlib\nc=pycdlib.PyCdlib();c.open(sys.argv[1])\n' +
      'print(" ".join(sorted(ch.file_identifier().decode() for ch in c.list_children(iso_path="/"))))\n' +
      'b=io.BytesIO();c.get_file_from_iso_fp(b,iso_path="/SYSTEM.CNF;1");print(b.getvalue().decode())\n' +
      'b=io.BytesIO();c.get_file_from_iso_fp(b,iso_path="/DISK1.CUE;1");print(len(b.getvalue()))';
    let saida = null;
    try { saida = execFileSync('python3', ['-c', py, iso], { stdio: ['ignore', 'pipe', 'pipe'] }).toString(); }
    catch (e) {
      const err = String(e.stderr || e.message);
      if (/No module named .?pycdlib/.test(err)) console.log('(pycdlib ausente: conferência da ISO pulada)');
      else ok(false, 'ISO não abriu no pycdlib: ' + err.trim().split('\n').pop());
    }
    if (saida) {
      for (const n of ['SYSTEM.CNF;1', 'SOTN_000.01;1', 'DISK1.BIN;1', 'DISK1_2.BIN;1', 'DISK1.CUE;1'])
        ok(saida.includes(n), 'na ISO: ' + n);
      ok(saida.includes('BOOT2 = cdrom0:\\SOTN_000.01;1'), 'SYSTEM.CNF');
      ok(saida.trim().endsWith(String(cue.length)), '.cue na ISO');
    }
    const zipArq = path.join(tmp, 't.zip');
    fs.writeFileSync(zipArq, Buffer.from(await K.gerarZipBlob(lista).arrayBuffer()));
    execFileSync('unzip', ['-tq', zipArq]);
    ok(execFileSync('unzip', ['-p', zipArq, 'APPS/SOTN/disk1.cue']).toString() === N.CUE, '.cue dentro do ZIP');
  } finally { fs.rmSync(tmp, { recursive: true, force: true }); }

  // 4. o disco de verdade (opcional)
  const pasta = process.argv[2];
  const faixa = (n) => path.join(pasta || '', `Castlevania - Symphony of the Night (USA) (Track ${n}).bin`);
  if (pasta && fs.existsSync(faixa(1)) && fs.existsSync(faixa(2)) && typeof fs.openAsBlob === 'function') {
    const b1 = await fs.openAsBlob(faixa(1)), b2 = await fs.openAsBlob(faixa(2));
    let r = await N.conferir([comNome(b1, 'Track 1.bin'), comNome(b2, 'Track 2.bin')]);
    ok(/SLUS_000\.67$/i.test(r.jogo.boot) && r.crc1Ok && r.crc2Ok, 'disco em faixas: ' + K.hex8(r.crc1) + ' ' + K.hex8(r.crc2));
    r = await N.conferir([comNome(new Blob([b1, b2]), 'SOTN.bin')]);
    ok(r.crc1Ok && r.crc2Ok, 'disco num .bin só');
    console.log('disco de verdade conferido');
  } else console.log('(sem a pasta do disco ou sem fs.openAsBlob: testes do disco de verdade pulados)');

  console.log(falhas ? `criador SOTN: ${falhas} falha(s)` : 'criador SOTN: testes OK');
  process.exit(falhas ? 1 : 0);
})().catch((e) => { console.log('ERRO', e); process.exit(1); });
