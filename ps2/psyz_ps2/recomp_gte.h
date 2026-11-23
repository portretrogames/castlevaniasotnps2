// SPDX-License-Identifier: MIT
// GTE (COP2) do código recompilado (recomp_rt.h): a emulação da GTE do PsyZ
// (psyz/src/psyz/libgte.c), a mesma que as funções da libgte usam, então o
// código traduzido e o C do port enxergam os mesmos registradores.
#ifndef RECOMP_GTE_H
#define RECOMP_GTE_H

unsigned int Psyz_GteDataRead(unsigned idx);
void Psyz_GteDataWrite(unsigned idx, unsigned int v);
unsigned int Psyz_GteCtrlRead(unsigned idx);
void Psyz_GteCtrlWrite(unsigned idx, unsigned int v);
void Psyz_GteCommand(unsigned int cmd);

#define rc_gte_dados(r, v) Psyz_GteDataWrite((r), (v))
#define rc_gte_le_dados(r) Psyz_GteDataRead(r)
#define rc_gte_ctrl(r, v) Psyz_GteCtrlWrite((r), (v))
#define rc_gte_le_ctrl(r) Psyz_GteCtrlRead(r)
#define rc_gte_cmd(c) Psyz_GteCommand(c)

#endif
