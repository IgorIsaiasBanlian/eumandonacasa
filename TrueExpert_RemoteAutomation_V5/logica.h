/*
 * Eu Mando na Casa V5 — lógica pura (agenda e hora)
 *
 * Copyright (C) 2026 Igor Isaias Banlian
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Nada aqui depende do Arduino: o mesmo arquivo é compilado no Uno e nos testes
 * que rodam no PC (veja testes/teste_logica.cpp).
 */
#pragma once

#include <stdint.h>

static const uint16_t MINUTOS_POR_DIA = 1440;
static const uint16_t MINUTO_NENHUM   = 0xFFFF;   // "ainda não avaliei nenhum minuto"

// Compara textos durante a compilação (usada para conferir o segredos.h)
constexpr bool textoIgual(const char* a, const char* b) {
  return *a == *b && (*a == '\0' || textoIgual(a + 1, b + 1));
}

struct Agenda {
  uint8_t ativo;          // 0 = desativada, 1 = ativa
  uint8_t hLig, mLig;     // horário de ligar
  uint8_t hDes, mDes;     // horário de desligar
};

static inline int8_t lerNum2(const char* p) {
  if (p[0] < '0' || p[0] > '9' || p[1] < '0' || p[1] > '9') return -1;
  return (int8_t)((p[0] - '0') * 10 + (p[1] - '0'));
}

static inline uint16_t minutosDoDia(uint8_t h, uint8_t m) {
  return (uint16_t)(h * 60u + m);
}

static inline bool agendaValida(const Agenda& a) {
  return a.ativo <= 1 && a.hLig < 24 && a.mLig < 60 && a.hDes < 24 && a.mDes < 60 &&
         minutosDoDia(a.hLig, a.mLig) != minutosDoDia(a.hDes, a.mDes);
}

// Formato exato: "A-HHMM-HHMM"  (ex.: "1-1830-2300"). Recusa sobras no fim.
static inline bool parseAgenda(const char* p, Agenda& a) {
  if ((p[0] != '0' && p[0] != '1') || p[1] != '-') return false;
  int8_t hl = lerNum2(p + 2);
  if (hl < 0) return false;
  int8_t ml = lerNum2(p + 4);
  if (ml < 0 || p[6] != '-') return false;
  int8_t hd = lerNum2(p + 7);
  if (hd < 0) return false;
  int8_t md = lerNum2(p + 9);
  if (md < 0 || p[11] != '\0') return false;
  Agenda t = { (uint8_t)(p[0] - '0'), (uint8_t)hl, (uint8_t)ml, (uint8_t)hd, (uint8_t)md };
  if (!agendaValida(t)) return false;
  a = t;
  return true;
}

// true se "agora" está dentro da janela ligar→desligar (aceita virar a meia-noite)
static inline bool dentroDaJanela(uint16_t agora, uint16_t lig, uint16_t des) {
  if (lig == des) return false;
  if (lig < des) return agora >= lig && agora < des;
  return agora >= lig || agora < des;
}

/*
 * Quantos minutos a agenda ainda precisa avaliar até chegar em "agora".
 * Ajusta "ultimo" para que o chamador só precise avançar de um em um.
 *
 *   0       : nada a fazer (mesmo minuto, ou o relógio recuou até 5 min e estes
 *             minutos já foram avaliados — evita disparar duas vezes)
 *   1 a 10  : avalia todos, inclusive os que o relógio pulou ao ser corrigido
 *   > 10    : salto grande (hora nova ou placa que ficou parada): só o atual
 */
static inline uint16_t minutosPendentes(uint16_t& ultimo, uint16_t agora) {
  if (ultimo >= MINUTOS_POR_DIA) ultimo = (agora + MINUTOS_POR_DIA - 1) % MINUTOS_POR_DIA;
  uint16_t avanco = (agora + MINUTOS_POR_DIA - ultimo) % MINUTOS_POR_DIA;
  if (avanco == 0 || avanco >= MINUTOS_POR_DIA - 5) return 0;
  if (avanco > 10) {
    ultimo = (agora + MINUTOS_POR_DIA - 1) % MINUTOS_POR_DIA;
    return 1;
  }
  return avanco;
}

// Converte epoch UTC + fuso em hora/minuto/segundo locais
static inline void dividirHora(uint32_t utc, int32_t fusoSeg, uint8_t& h, uint8_t& m, uint8_t& s) {
  int32_t t = (int32_t)(utc % 86400UL) + (fusoSeg % 86400L);
  if (t < 0)       t += 86400L;
  if (t >= 86400L) t -= 86400L;
  uint32_t sd = (uint32_t)t;
  h = (uint8_t)(sd / 3600UL);
  m = (uint8_t)((sd % 3600UL) / 60UL);
  s = (uint8_t)(sd % 60UL);
}

/*
 * A energia voltou e o relé retomou o estado gravado em "utcGravado". A agenda
 * teria mudado esse estado depois disso, enquanto a placa estava desligada?
 * Se sim, "ligar" diz como o relé deveria estar agora.
 */
static inline bool agendaMudouDepois(const Agenda& a, uint32_t utcAgora, int32_t fusoSeg,
                                     uint32_t utcGravado, bool& ligar) {
  if (!a.ativo) return false;
  uint8_t h, m, s;
  dividirHora(utcAgora, fusoSeg, h, m, s);
  uint16_t agora = minutosDoDia(h, m);
  uint16_t lig   = minutosDoDia(a.hLig, a.mLig);
  uint16_t des   = minutosDoDia(a.hDes, a.mDes);
  ligar = dentroDaJanela(agora, lig, des);
  uint16_t evento = ligar ? lig : des;                // último horário que já passou
  uint32_t passou = ((agora + MINUTOS_POR_DIA - evento) % MINUTOS_POR_DIA) * 60UL + s;
  return utcGravado < utcAgora - passou;
}

// Segundos do NTP (desde 1900) → epoch Unix. A conta é sem sinal de propósito:
// em 07/02/2036 o contador do NTP volta a zero e o resultado continua certo.
static inline uint32_t ntpParaUnix(uint32_t seg1900) {
  return seg1900 - 2208988800UL;
}

// Lê um inteiro decimal sem sinal que ocupa o texto inteiro (recusa vazio,
// letras e valores que estouram 32 bits)
static inline bool lerUint32(const char* p, uint32_t& v) {
  uint32_t r = 0;
  uint8_t  n = 0;
  while (p[n] >= '0' && p[n] <= '9') {
    if (r > 429496729UL || (r == 429496729UL && p[n] > '5')) return false;
    r = r * 10 + (uint32_t)(p[n] - '0');
    n++;
  }
  if (n == 0 || p[n] != '\0') return false;
  v = r;
  return true;
}

/*
 * O instante assinado pelo navegador ("carimbo", em ms do relógio do Arduino)
 * só vale se for mais novo que o último aceito e estiver perto de agora. É o que
 * impede reenviar um comando capturado na rede. As contas usam a diferença com
 * sinal, então continuam certas quando millis() dá a volta (49 dias).
 */
static inline bool carimboValido(uint32_t carimbo, uint32_t ultimo, bool haUltimo, uint32_t agora) {
  int32_t idade = (int32_t)(agora - carimbo);
  if (idade < -2000L || idade > 15000L) return false;
  return !haUltimo || (int32_t)(carimbo - ultimo) > 0;
}

/*
 * Depois de 20 s o último carimbo não serve mais para nada: qualquer pedido
 * anterior a ele já é recusado pela idade. Precisa ser esquecido, porque após 24
 * dias sem uso a diferença com sinal inverteria e recusaria todos os comandos.
 */
static inline bool carimboDispensavel(uint32_t ultimo, uint32_t agora) {
  return (uint32_t)(agora - ultimo + 2000UL) > 22000UL;
}
