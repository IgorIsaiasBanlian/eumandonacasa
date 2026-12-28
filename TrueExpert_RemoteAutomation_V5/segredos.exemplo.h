/*
 * Modelo de configuração particular da V5.
 *
 *   1. Copie este arquivo, na mesma pasta, com o nome  segredos.h
 *   2. Troque a senha e ajuste a rede.
 *
 * O segredos.h está no .gitignore: ele nunca deve ir para o GitHub.
 */
#pragma once

// ─── Login ───────────────────────────────────────────────────────────────────
// Mínimo de 8 caracteres. Se for acessar pela internet, use 12 ou mais, sem
// palavras fáceis. Acentos e símbolos funcionam; evite só aspas (") e barra (\).
#define USUARIO "admin"
#define SENHA   "troque-esta-senha"

// ─── Rede ────────────────────────────────────────────────────────────────────
// O gateway (IP do roteador) precisa estar certo para acertar a hora pela
// internet e para o acesso de fora de casa funcionar.
#define REDE_IP       192, 168, 1, 99
#define REDE_GATEWAY  192, 168, 1, 1
#define REDE_MASCARA  255, 255, 255, 0
#define REDE_PORTA    80
#define REDE_MAC      0x90, 0xA2, 0xDA, 0x00, 0x9B, 0x36   // único para cada placa na rede
