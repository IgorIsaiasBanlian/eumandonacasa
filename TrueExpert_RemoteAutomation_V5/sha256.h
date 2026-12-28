/*
 * Eu Mando na Casa V5 — SHA-256 (FIPS 180-4) e HMAC-SHA256 (RFC 2104)
 *
 * Copyright (C) 2026 Igor Isaias Banlian
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Versão enxuta para o ATmega328P: usa só 64 bytes para o bloco (o "W" do padrão
 * é recalculado no lugar) e guarda a tabela de constantes na flash.
 */
#pragma once

#include <stdint.h>
#include <string.h>

#ifdef __AVR__
  #include <avr/pgmspace.h>
  #define SHA_FLASH      PROGMEM
  #define SHA_LER32(p)   pgm_read_dword(p)
#else
  #define SHA_FLASH
  #define SHA_LER32(p)   (*(p))
#endif

static const uint32_t SHA_K[64] SHA_FLASH = {
  0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
  0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
  0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
  0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
  0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
  0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
  0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
  0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};

static const uint32_t SHA_H0[8] SHA_FLASH = {
  0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19
};

class Sha256 {
  uint32_t h[8];
  uint32_t w[16];     // bloco atual; a cada byte recebido entra em big-endian
  uint32_t total;     // bytes recebidos

  static uint32_t rot(uint32_t x, uint8_t n) { return (x >> n) | (x << (32 - n)); }

  void bloco() {
    uint32_t v[8];
    memcpy(v, h, sizeof(v));
    for (uint8_t i = 0; i < 64; i++) {
      if (i >= 16) {
        uint32_t a = w[(i + 1) & 15], b = w[(i + 14) & 15];
        w[i & 15] += w[(i + 9) & 15] + (rot(a, 7) ^ rot(a, 18) ^ (a >> 3))
                                     + (rot(b, 17) ^ rot(b, 19) ^ (b >> 10));
      }
      uint32_t t1 = v[7] + (rot(v[4], 6) ^ rot(v[4], 11) ^ rot(v[4], 25))
                  + ((v[4] & v[5]) ^ (~v[4] & v[6])) + SHA_LER32(&SHA_K[i]) + w[i & 15];
      uint32_t t2 = (rot(v[0], 2) ^ rot(v[0], 13) ^ rot(v[0], 22))
                  + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
      memmove(&v[1], &v[0], 7 * sizeof(uint32_t));
      v[4] += t1;
      v[0]  = t1 + t2;
    }
    for (uint8_t i = 0; i < 8; i++) h[i] += v[i];
  }

public:
  void iniciar() {
    for (uint8_t i = 0; i < 8; i++) h[i] = SHA_LER32(&SHA_H0[i]);
    total = 0;
  }
  void byte1(uint8_t b) {
    uint8_t i = (total >> 2) & 15;
    w[i] = (w[i] << 8) | b;
    total++;
    if ((total & 63) == 0) bloco();
  }
  void somar(const void* dados, uint16_t n) {
    const uint8_t* p = (const uint8_t*)dados;
    while (n--) byte1(*p++);
  }
  void terminar(uint8_t saida[32]) {
    uint32_t bits = total * 8;
    byte1(0x80);
    while ((total & 63) != 56) byte1(0);
    for (uint8_t i = 0; i < 4; i++) byte1(0);   // parte alta do tamanho: sempre zero aqui
    for (int8_t s = 24; s >= 0; s -= 8) byte1((uint8_t)(bits >> s));
    for (uint8_t i = 0; i < 32; i++) saida[i] = (uint8_t)(h[i >> 2] >> (24 - 8 * (i & 3)));
  }
};

// HMAC com chave de 32 bytes (é sempre o caso aqui)
static void hmacSha256(const uint8_t chave[32], const void* msg, uint16_t n, uint8_t saida[32]) {
  Sha256 s;
  s.iniciar();
  for (uint8_t i = 0; i < 64; i++) s.byte1((i < 32 ? chave[i] : 0) ^ 0x36);
  s.somar(msg, n);
  s.terminar(saida);
  s.iniciar();
  for (uint8_t i = 0; i < 64; i++) s.byte1((i < 32 ? chave[i] : 0) ^ 0x5c);
  s.somar(saida, 32);
  s.terminar(saida);
}

/*
 * Transforma "usuario:senha" na chave que assina os comandos. As repetições
 * encarecem quem tenta adivinhar a senha a partir de uma assinatura capturada.
 */
static const uint16_t REPETICOES_CHAVE = 256;

static void derivarChave(const char* usuarioSenha, uint8_t chave[32]) {
  Sha256 s;
  s.iniciar();
  s.somar(usuarioSenha, (uint16_t)strlen(usuarioSenha));
  s.terminar(chave);
  for (uint16_t i = 1; i < REPETICOES_CHAVE; i++) {
    s.iniciar();
    s.somar(chave, 32);
    s.terminar(chave);
  }
}
