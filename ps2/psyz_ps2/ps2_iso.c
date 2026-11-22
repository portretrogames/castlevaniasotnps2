// SPDX-License-Identifier: MIT
// Arquivos do jogo lidos de DENTRO da imagem do disco (.bin), sem a pasta
// extraída disks/us: o pendrive fica só com o ELF e o .cue/.bin do usuário.
//
// O src/pc abre "disks/us/BIN/F_TITLE0.BIN" e afins (io.c, patch): no PS2,
// Ps2Iso_Abrir procura o arquivo no ISO9660 da faixa 1 e devolve um FILE*
// (funopen) que lê os 2048 bytes de dados de cada setor bruto de 2352. Arquivo
// marcado como Form 2 no XA (vídeo/áudio) sai com os setores brutos inteiros,
// igual à extração do sotn-disk que a versão PC usa.
//
// Leitura em blocos de BLOCO setores brutos numa ida ao pendrive (cada ida
// custa vários ms no console). Só a thread do jogo usa (a música XA tem leitor
// próprio, ps2_xa.c).
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ps2_interno.h"

#define RAW 2352
#define DADOS 2048
#define BLOCO 32 // setores brutos por leitura (75 KB)

static FILE* bin;
static long bin_setores;
static int desloc; // início dos dados no setor bruto: 24 (modo 2) ou 16 (modo 1)
static uint32_t raiz_lba, raiz_tam;
static uint8_t bloco[BLOCO * RAW] __attribute__((aligned(64)));
static long bloco_ini = -1;
static int bloco_n;
static unsigned est_leituras;

// Ponteiro para o setor bruto lba (do bloco em memória); NULL se não deu.
static const uint8_t* Setor(long lba) {
    if (!bin || lba < 0 || lba >= bin_setores) {
        return NULL;
    }
    if (bloco_ini < 0 || lba < bloco_ini || lba >= bloco_ini + bloco_n) {
        long n = bin_setores - lba;
        if (n > BLOCO) {
            n = BLOCO;
        }
        if (fseek(bin, lba * (long)RAW, SEEK_SET) != 0 ||
            fread(bloco, RAW, (size_t)n, bin) != (size_t)n) {
            bloco_ini = -1;
            return NULL;
        }
        bloco_ini = lba;
        bloco_n = (int)n;
        est_leituras++;
    }
    return &bloco[(lba - bloco_ini) * RAW];
}

static uint32_t Le32(const uint8_t* p) {
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
}

// ---- arquivo aberto (funopen) -------------------------------------------------
typedef struct {
    uint32_t lba, tam; // tam em bytes como o jogo vê (2048 ou 2352 por setor)
    int bruto;         // Form 2: setores brutos inteiros
    long pos;
} Arq;

static int ArqLer(void* c, char* dst, int n) {
    Arq* a = c;
    int feito = 0;
    int por_setor = a->bruto ? RAW : DADOS;
    while (feito < n && (uint32_t)a->pos < a->tam) {
        long setor = a->pos / por_setor, off = a->pos % por_setor;
        const uint8_t* s = Setor((long)a->lba + setor);
        if (!s) {
            break;
        }
        long k = por_setor - off;
        if (k > n - feito) {
            k = n - feito;
        }
        if (k > (long)a->tam - a->pos) {
            k = (long)a->tam - a->pos;
        }
        memcpy(dst + feito, s + (a->bruto ? 0 : desloc) + off, (size_t)k);
        feito += (int)k;
        a->pos += k;
    }
    return feito;
}

static fpos_t ArqPosicionar(void* c, fpos_t off, int de) {
    Arq* a = c;
    long p = de == SEEK_SET ? (long)off : de == SEEK_CUR ? a->pos + (long)off
                                                          : (long)a->tam + (long)off;
    if (p < 0) {
        return -1;
    }
    a->pos = p;
    return p;
}

static int ArqFechar(void* c) {
    free(c);
    return 0;
}

// ---- diretórios do ISO9660 ---------------------------------------------------
// Procura "nome" (sem ";1", maiúsculas/minúsculas iguais) no diretório
// (lba, tam). 1 = achou: preenche lba/tam/dir/form2.
static int Procurar(uint32_t dlba, uint32_t dtam, const char* nome, size_t nlen,
                    uint32_t* lba, uint32_t* tam, int* dir, int* form2) {
    if (nlen > 0 && nome[nlen - 1] == '.') {
        nlen--; // "XA_STR1." = "XA_STR1"
    }
    for (uint32_t s = 0; s * DADOS < dtam; s++) {
        const uint8_t* setor = Setor((long)dlba + s);
        if (!setor) {
            return 0;
        }
        const uint8_t* d = setor + desloc;
        for (int i = 0; i < DADOS;) {
            int len = d[i];
            if (len == 0) {
                break; // o resto do setor não tem registro
            }
            if (i + len > DADOS || len < 34) {
                break;
            }
            const uint8_t* r = &d[i];
            int nl = r[32];
            const char* rn = (const char*)&r[33];
            int base = nl;
            for (int k = 0; k < nl; k++) {
                if (rn[k] == ';') {
                    base = k;
                    break;
                }
            }
            if (base > 0 && rn[base - 1] == '.') {
                base--; // "NOME." (sem extensão)
            }
            if ((size_t)base == nlen && nl > 0 && rn[0] > 1) {
                int igual = 1;
                for (size_t k = 0; k < nlen && igual; k++) {
                    igual = toupper((unsigned char)rn[k]) == toupper((unsigned char)nome[k]);
                }
                if (igual) {
                    *lba = Le32(&r[2]);
                    *tam = Le32(&r[10]);
                    *dir = (r[25] & 2) != 0;
                    // área do sistema (XA) depois do nome, alinhada em 2:
                    // atributos em big-endian, bit 0x1000 = Form 2
                    // (0x4000 = faixa de áudio do CD: o sotn-disk extrai vazio)
                    *form2 = 0;
                    int su = 33 + nl + ((nl & 1) ? 0 : 1);
                    if (su + 14 <= len && r[su + 6] == 'X' && r[su + 7] == 'A') {
                        int attr = (r[su + 4] << 8) | r[su + 5];
                        *form2 = (attr & 0x1000) != 0;
                        if (attr & 0x4000) {
                            *tam = 0;
                        }
                    }
                    return 1;
                }
            }
            i += len;
        }
    }
    return 0;
}

// ---- interface ----------------------------------------------------------------
int Ps2Iso_Montar(const char* cue) {
    // 1ª linha FILE "..." do .cue = a faixa de dados, relativa à pasta do .cue
    FILE* f = fopen(cue, "r");
    if (!f) {
        printf("ps2: iso: não abri %s\n", cue);
        return 0;
    }
    char lin[512], nome[PS2_CAMINHO_MAX] = "";
    while (fgets(lin, sizeof(lin), f)) {
        char* p = lin;
        while (*p == ' ' || *p == '\t') {
            p++;
        }
        if (strncmp(p, "FILE", 4) == 0) {
            char* a = strchr(p, '"');
            char* b = a ? strchr(a + 1, '"') : NULL;
            if (a && b && (size_t)(b - a - 1) < sizeof(nome)) {
                memcpy(nome, a + 1, (size_t)(b - a - 1));
                nome[b - a - 1] = 0;
            }
            break;
        }
    }
    fclose(f);
    if (!nome[0]) {
        printf("ps2: iso: %s sem linha FILE\n", cue);
        return 0;
    }
    char caminho[PS2_CAMINHO_MAX * 2];
    const char* barra = strrchr(cue, '/');
    if (barra) {
        snprintf(caminho, sizeof(caminho), "%.*s/%s", (int)(barra - cue), cue, nome);
    } else {
        snprintf(caminho, sizeof(caminho), "%s", nome);
    }
    bin = fopen(caminho, "rb");
    if (!bin) {
        printf("ps2: iso: não abri %s\n", caminho);
        return 0;
    }
    setvbuf(bin, NULL, _IONBF, 0); // os blocos já são grandes
    fseek(bin, 0, SEEK_END);
    bin_setores = ftell(bin) / RAW;
    // descritor primário no setor 16: modo do setor no byte 15
    bloco_ini = -1;
    const uint8_t* s = Setor(16);
    if (s) {
        desloc = s[15] == 2 ? 24 : 16;
    }
    if (!s || s[desloc] != 1 || memcmp(&s[desloc + 1], "CD001", 5) != 0) {
        printf("ps2: iso: %s não tem ISO9660 no setor 16\n", caminho);
        fclose(bin);
        bin = NULL;
        return 0;
    }
    raiz_lba = Le32(&s[desloc + 156 + 2]);
    raiz_tam = Le32(&s[desloc + 156 + 10]);
    printf("ps2: iso: arquivos lidos de dentro de %s (%ld setores, modo %d)\n", caminho,
           bin_setores, desloc == 24 ? 2 : 1);
    return 1;
}

int Ps2Iso_Montado(void) { return bin != NULL; }

FILE* Ps2Iso_Abrir(const char* caminho) {
    if (!bin) {
        return NULL;
    }
    uint32_t lba = raiz_lba, tam = raiz_tam;
    int dir = 1, form2 = 0;
    const char* p = caminho;
    while (*p) {
        while (*p == '/') {
            p++;
        }
        size_t n = strcspn(p, "/");
        if (!n) {
            break;
        }
        if (!dir || !Procurar(lba, tam, p, n, &lba, &tam, &dir, &form2)) {
            return NULL;
        }
        p += n;
    }
    if (dir) {
        return NULL;
    }
    Arq* a = calloc(1, sizeof(Arq));
    if (!a) {
        return NULL;
    }
    a->lba = lba;
    a->bruto = form2;
    // Form 2: o tamanho no diretório conta 2048 por setor; o arquivo bruto tem 2352
    a->tam = form2 ? (tam + DADOS - 1) / DADOS * RAW : tam;
    FILE* f = funopen(a, ArqLer, NULL, ArqPosicionar, ArqFechar);
    if (!f) {
        free(a);
    }
    return f;
}

unsigned Ps2Iso_Leituras(void) { return est_leituras; }
