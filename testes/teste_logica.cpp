/*
 * Testes da lógica pura da V5. Rodam no PC, sem Arduino:
 *   g++ -std=gnu++11 -Wall -Wextra -o teste testes/teste_logica.cpp && ./teste
 *
 * Copyright (C) 2026 Igor Isaias Banlian
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include <cstdio>
#include <string>
#include "../TrueExpert_RemoteAutomation_V5/logica.h"
#include "../TrueExpert_RemoteAutomation_V5/sha256.h"

static int falhas = 0, total = 0;
#define CONFERE(cond) do { total++; if (!(cond)) { falhas++; printf("FALHOU linha %d: %s\n", __LINE__, #cond); } } while (0)

static std::string hex(const uint8_t* b, int n) {
  std::string s; char t[3];
  for (int i = 0; i < n; i++) { snprintf(t, sizeof t, "%02x", b[i]); s += t; }
  return s;
}
static std::string sha(const std::string& m) {
  Sha256 s; uint8_t r[32]; s.iniciar(); s.somar(m.data(), (uint16_t)m.size()); s.terminar(r); return hex(r, 32);
}

static void testeAgenda() {
  Agenda a;
  CONFERE(parseAgenda("1-1830-2300", a) && a.ativo == 1 && a.hLig == 18 && a.mLig == 30 && a.hDes == 23 && a.mDes == 0);
  CONFERE(parseAgenda("0-0000-2359", a) && a.ativo == 0);
  const char* ruins[] = { "", "1", "1-", "1-18", "1-1830", "1-1830-", "1-1830-23", "2-1830-2300", "1-2430-2300",
                          "1-1860-2300", "1-1830-1830", "1-1830-2300x", "1 1830-2300", "1-18a0-2300", "1-1830-2360" };
  for (const char* r : ruins) CONFERE(!parseAgenda(r, a));
}

static void testeJanela() {
  CONFERE(dentroDaJanela(1110, 1110, 1380) && !dentroDaJanela(1380, 1110, 1380) && !dentroDaJanela(1109, 1110, 1380));
  CONFERE(dentroDaJanela(1439, 1320, 360) && dentroDaJanela(0, 1320, 360) && !dentroDaJanela(360, 1320, 360) && !dentroDaJanela(700, 1320, 360));
  CONFERE(!dentroDaJanela(600, 600, 600));
}

static void testeMinutos() {
  uint16_t u = MINUTO_NENHUM;
  CONFERE(minutosPendentes(u, 0) == 1 && u == 1439);            // primeira vez: só o minuto atual
  u = 721; CONFERE(minutosPendentes(u, 721) == 0);              // mesmo minuto
  u = 721; CONFERE(minutosPendentes(u, 720) == 0 && u == 721);  // recuo pequeno: não repete
  u = 721; CONFERE(minutosPendentes(u, 716) == 0);              // recuo de 5
  u = 721; CONFERE(minutosPendentes(u, 715) == 1 && u == 714);  // recuo grande: hora nova
  u = 720; CONFERE(minutosPendentes(u, 723) == 3 && u == 720);  // pulou minutos: avalia todos
  u = 1438; CONFERE(minutosPendentes(u, 1) == 3);               // atravessa a meia-noite
  u = 0; CONFERE(minutosPendentes(u, 1439) == 0);               // recuo atravessando a meia-noite
  u = 100; CONFERE(minutosPendentes(u, 900) == 1 && u == 899);  // salto grande
  // Um dia inteiro, minuto a minuto: cada minuto é avaliado exatamente uma vez
  u = MINUTO_NENHUM; int visto[1440] = {0};
  for (int t = 0; t < 1440; t++) for (uint16_t n = minutosPendentes(u, (uint16_t)t); n; n--) { u = (u + 1) % 1440; visto[u]++; }
  bool ok = true; for (int v : visto) ok = ok && v == 1;
  CONFERE(ok);
}

static void testeHora() {
  uint8_t h, m, s;
  dividirHora(1798461296UL, -10800, h, m, s); CONFERE(h == (1798461296UL - 10800) % 86400 / 3600);
  dividirHora(3600, -10800, h, m, s); CONFERE(h == 22 && m == 0 && s == 0);
  dividirHora(86399, 3600, h, m, s);  CONFERE(h == 0 && m == 59 && s == 59);
  CONFERE(ntpParaUnix(3913056000UL) == 1704067200UL);           // 01/01/2024
  CONFERE(ntpParaUnix(0xFFFFFFFFUL) + 1 == ntpParaUnix(0));     // virada de 07/02/2036
  CONFERE(ntpParaUnix(0) == 2085978496UL);
}

// Sorteia quedas de energia e confere com uma casa imaginária onde a luz não caiu
static void testeQuedaDeEnergia() {
  uint32_t semente = 12345;
  auto sorteia = [&](uint32_t n) { semente = semente * 1664525u + 1013904223u; return (semente >> 8) % n; };
  const int32_t FUSO = -10800;
  int divergencias = 0;
  for (int caso = 0; caso < 20000; caso++) {
    Agenda a = { 1, (uint8_t)sorteia(24), (uint8_t)sorteia(60), (uint8_t)sorteia(24), (uint8_t)sorteia(60) };
    if (!agendaValida(a)) continue;
    bool     gravado = sorteia(2);                       // última mudança antes da queda
    uint32_t quando  = 1798400000u + sorteia(86400);
    uint32_t volta   = quando + sorteia(sorteia(2) ? 7200 : 3 * 86400);
    bool certo = gravado;                                // sem queda: a agenda agiria em cada horário
    for (uint32_t t = quando + 1; t <= volta; t++) {
      if (t % 60) continue;
      uint8_t h, m, s; dividirHora(t, FUSO, h, m, s);
      if (h == a.hLig && m == a.mLig) certo = true;
      if (h == a.hDes && m == a.mDes) certo = false;
    }
    bool ligar = false, r = gravado;
    if (agendaMudouDepois(a, volta, FUSO, quando, ligar)) r = ligar;
    if (r != certo) divergencias++;
  }
  CONFERE(divergencias == 0);
  bool ligar;
  Agenda off = { 0, 18, 0, 23, 0 }, on = { 1, 18, 0, 23, 0 };
  CONFERE(!agendaMudouDepois(off, 1798400000u, FUSO, 0, ligar));       // agenda desativada não interfere
  CONFERE(agendaMudouDepois(on, 1798400000u, FUSO, 0, ligar));         // hora da gravação desconhecida: vale a agenda
}

static void testeNumeros() {
  uint32_t v;
  CONFERE(lerUint32("0", v) && v == 0);
  CONFERE(lerUint32("4294967295", v) && v == 4294967295UL);
  CONFERE(!lerUint32("4294967296", v) && !lerUint32("99999999999", v) && !lerUint32("", v) && !lerUint32("12a", v) && !lerUint32("-1", v));
}

static void testeCarimbo() {
  CONFERE(carimboValido(5000, 4999, true, 5200) && !carimboValido(5000, 5000, true, 5200) && !carimboValido(4000, 5000, true, 5200));
  CONFERE(!carimboValido(1000, 0, false, 17000) && !carimboValido(9000, 0, false, 5000) && carimboValido(5000, 0, false, 5000));
  CONFERE(carimboValido(100, 0xFFFFFF00UL, true, 200));         // atravessa o estouro do millis()
  CONFERE(!carimboValido(0xFFFFFF00UL, 100, true, 200));
  // Painel sem uso por 1 minuto, 25, 40 ou 49 dias: o carimbo antigo é esquecido
  const uint32_t ocioso[] = { 60000UL, 25UL * 86400000UL, 40UL * 86400000UL, 49UL * 86400000UL };
  for (uint32_t t : ocioso) CONFERE(carimboDispensavel(5000, 5000 + t) && carimboValido(5000 + t, 5000, false, 5000 + t));
  CONFERE(!carimboDispensavel(5000, 5000) && !carimboDispensavel(6500, 5000) && !carimboDispensavel(5000, 25000));
  // Esquecer é seguro: tudo que é anterior ao último já está velho demais
  for (uint32_t c = 0; c <= 5000; c += 250) CONFERE(!carimboValido(c, 0, false, 5000 + 20001));
}

static void testeSha() {
  CONFERE(sha("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  CONFERE(sha("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  CONFERE(sha("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
  CONFERE(sha(std::string(1000, 'a')) == "41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3");
  // Todos os tamanhos de 0 a 200 bytes, conferidos com o hashlib do Python
  Sha256 acc; uint8_t d[32]; acc.iniciar();
  for (int n = 0; n <= 200; n++) {
    uint8_t m[200]; for (int i = 0; i < n; i++) m[i] = (uint8_t)(i * 7 + n);
    Sha256 s; s.iniciar(); s.somar(m, (uint16_t)n); s.terminar(d); acc.somar(d, 32);
  }
  acc.terminar(d);
  CONFERE(hex(d, 32) == "e673d33f6940a6d3856d0d305fd88363ae0ba3b96e2411d8ddd5e0dd443f4525");
  derivarChave("casa:minha-senha-\u20ac", d);
  CONFERE(hex(d, 32) == "c8ab9f1474db780ae6a017b0b0592cd00771ce3ad49f925fb00be00bb0867ca3");
  // HMAC: caso 1 da RFC 4231 (chave de 20 bytes completada com zeros até 32, que é equivalente)
  uint8_t k[32] = {0}, r[32]; memset(k, 0x0b, 20);
  hmacSha256(k, "Hi There", 8, r);
  CONFERE(hex(r, 32) == "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7");
}

int main() {
  testeAgenda(); testeJanela(); testeMinutos(); testeHora(); testeQuedaDeEnergia(); testeNumeros(); testeCarimbo(); testeSha();
  printf("%d de %d verificacoes passaram\n", total - falhas, total);
  return falhas ? 1 : 0;
}
