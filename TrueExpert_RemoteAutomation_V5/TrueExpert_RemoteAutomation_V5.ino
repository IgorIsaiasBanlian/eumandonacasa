/*
 * True eXpert Remote Automation V5.1
 *
 * Copyright (C) 2026 Igor Isaias Banlian
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Este programa é software livre: você pode redistribuí-lo e/ou modificá-lo sob
 * os termos da GNU General Public License, versão 3, publicada pela Free Software
 * Foundation. É distribuído SEM NENHUMA GARANTIA. Veja o arquivo LICENSE.
 * ─────────────────────────────────────────────────────────────────────────────
 * Servidor web embarcado que controla relés, com agenda diária e hora por NTP.
 *
 * Hardware alvo : Arduino Uno + Shield Ethernet W5100 (também compila no Mega)
 * Biblioteca    : Ethernet 2.0 ou mais nova
 *
 * ANTES DE COMPILAR: copie segredos.exemplo.h para segredos.h e troque a senha.
 *
 * Arquivos do sketch:
 *   segredos.h   login e rede (só seu, fora do Git)
 *   logica.h     agenda e hora, sem depender do Arduino (testada no PC)
 *   sha256.h     assinatura dos comandos
 *   pagina.h     página web comprimida (gerada de ferramentas/pagina.html)
 *
 * Como o login funciona, sem HTTPS (que não cabe no Uno):
 *   - a senha nunca trafega: ela vira uma chave, calculada nos dois lados;
 *   - cada comando leva a sessão desta inicialização, o instante e uma assinatura
 *     HMAC-SHA256 dos dois com o comando;
 *   - o Arduino só aceita instantes mais novos que o último, então repetir um
 *     pedido capturado na rede não funciona.
 * ─────────────────────────────────────────────────────────────────────────────
 */

#include <SPI.h>
#include <Ethernet.h>
#include <utility/w5100.h>
#include <EEPROM.h>
#include <avr/pgmspace.h>
#include <avr/wdt.h>

#if __has_include("segredos.h")
  #include "segredos.h"
#else
  #error "Falta o segredos.h: copie segredos.exemplo.h com o nome segredos.h e troque a senha."
#endif

#include "logica.h"
#include "sha256.h"
#include "pagina.h"

// ═════════════════════════════════════════════════════════════════════════════
// CONFIGURAÇÃO
// ═════════════════════════════════════════════════════════════════════════════

// MODO_TOGGLE : o relé mantém o estado (liga / desliga)
// MODO_PULSE  : liga por PULSE_MS e desliga sozinho (portão, campainha, fechadura)
enum ModoRele : uint8_t { MODO_TOGGLE = 0, MODO_PULSE = 1 };

struct Rele {
  uint8_t  pino;
  ModoRele modo;
  char     nome[20];     // até 19 bytes (letra acentuada ocupa 2)
};

// Uma linha por relé, no máximo 8. A página e as rotas se ajustam sozinhas.
// Pinos já usados pelo shield: 4 (cartão SD) e 10 a 13 (no Mega: 4, 10 e 50 a 53).
static const Rele RELES[] PROGMEM = {
  { 8, MODO_TOGGLE, "Quarto"  },
  { 9, MODO_TOGGLE, "Garagem" },
};
static const uint8_t NUM_RELES = sizeof(RELES) / sizeof(RELES[0]);

// Nível que LIGA o relé: HIGH, ou LOW para os módulos acionados em nível baixo
static const uint8_t NIVEL_LIGADO = HIGH;

static const uint16_t PULSE_MS      = 200;             // duração do pulso
static const int32_t  FUSO_SEGUNDOS = -3L * 3600L;     // Brasília (UTC-3)

// 1 = mensagens no Monitor Serial (9600 baud); 0 = desligado, economiza flash
#define DEBUG_SERIAL 1

// Reinicia a placa sozinha se ela travar por 8 s. Só mude para 0 se a sua placa
// ficar reiniciando sem parar (acontece com o bootloader antigo de alguns Mega).
#define USAR_WATCHDOG 1

// ─── Limites de rede ─────────────────────────────────────────────────────────
static const uint16_t ESPERA_CLIENTE_MS  = 3000;       // conexão aberta sem pedir nada
static const uint16_t LEITURA_MS         = 500;        // para a 1ª linha chegar inteira
static const uint16_t ENVIO_BLOCO_MS     = 4000;       // para o cliente aceitar um bloco
static const uint16_t ENVIO_TOTAL_MS     = 20000;      // para a resposta inteira
static const uint8_t  ERROS_ATE_BLOQUEIO = 5;          // erros de senha por endereço IP...
static const uint32_t BLOQUEIO_MS        = 30000UL;    // ...e depois 1 tentativa a cada 30 s

// ─── NTP ─────────────────────────────────────────────────────────────────────
static const uint8_t NTP_IPS[][4] PROGMEM = {
  { 200, 160,   7, 186 },   // a.st1.ntp.br
  { 200, 160,   0,   8 },   // a.ntp.br
  { 216, 239,  35,   0 }    // time1.google.com
};
static const uint8_t  NTP_QTD           = sizeof(NTP_IPS) / sizeof(NTP_IPS[0]);
static const uint16_t NTP_PORTA_LOCAL   = 8888;
static const uint16_t NTP_TIMEOUT_MS    = 1500;        // não trava: o loop segue rodando
static const uint32_t NTP_RESYNC_MS     = 3600000UL;   // com a hora certa, confere a cada 1 h
static const uint32_t NTP_RETRY_MS      = 60000UL;
static const uint32_t NTP_RETRY_RAPIDO  = 5000UL;
static const uint8_t  NTP_RAPIDAS       = 3;           // tentativas rápidas antes de ir a 60 s
static const uint8_t  NTP_DESISTE       = 60;          // ~1 h sem resposta: aceita a do navegador

// ─── EEPROM ──────────────────────────────────────────────────────────────────
// A agenda usa o mesmo formato da V4: quem atualiza não perde os horários.
static const int     EEPROM_CONFIG   = 0;
static const int     EEPROM_PARTIDAS = 64;             // quantas vezes a placa já ligou
static const uint8_t EEPROM_MAGIC    = 0xA7;
static const int     EEPROM_VOLTA    = 72;             // 1 byte por relé: a escolha do painel
static const int     EEPROM_ESTADOS  = 80;             // 5 bytes por relé: EstadoSalvo
static const uint8_t COMO_ESTAVA     = 0xA1;           // outro valor = volta desligado
static const uint8_t SALVO_DESLIGADO = 0xB0;
static const uint8_t SALVO_LIGADO    = 0xB1;

// ─── Conferências em tempo de compilação ─────────────────────────────────────
static_assert(!textoIgual(SENHA, "troque-esta-senha"), "Troque a SENHA no segredos.h.");
static_assert(!textoIgual(SENHA, "senha123"), "Essa SENHA ficou publica na V4: escolha outra no segredos.h.");
static_assert(sizeof(SENHA) - 1 >= 8, "A SENHA do segredos.h precisa de pelo menos 8 caracteres.");
static_assert(NUM_RELES >= 1 && NUM_RELES <= 8, "Configure de 1 a 8 reles.");

// ═════════════════════════════════════════════════════════════════════════════
// TIPOS E ESTADO
// ═════════════════════════════════════════════════════════════════════════════

#if DEBUG_SERIAL
  #define DBG_BEGIN()  Serial.begin(9600)
  #define DBG(x)       Serial.print(x)
  #define DBGLN(x)     Serial.println(x)
#else
  #define DBG_BEGIN()
  #define DBG(x)
  #define DBGLN(x)
#endif

enum FonteHora : uint8_t { FONTE_NENHUMA = 0, FONTE_NAVEGADOR = 1, FONTE_NTP = 2 };
enum Acesso    : uint8_t { ACESSO_OK, ACESSO_NEGADO, ACESSO_VENCIDO, ACESSO_BLOQUEADO, ACESSO_INVALIDO };

struct ConfigAgenda { uint8_t magic; Agenda ag[NUM_RELES]; };
static_assert(sizeof(ConfigAgenda) <= 64, "A agenda invadiria outra area da EEPROM.");

// Último estado de um relé que "volta como estava", e quando ele foi definido
struct EstadoSalvo { uint8_t marca; uint32_t quando; };   // quando = 0: hora desconhecida

// Fica fora da área zerada no boot: sobrevive a um reset, mas não à falta de
// energia. Assim, se o watchdog reiniciar a placa, ela não desliga o que estava
// ligado nem repete um pulso que já foi dado.
struct Memoria { uint16_t marca; uint8_t ligados; uint16_t ultimoMinuto; uint8_t soma; };
static Memoria mem __attribute__((section(".noinit")));
static const uint16_t MEMORIA_MARCA = 0x5E50;

struct Falha  { uint32_t ip; uint32_t quando; uint8_t erros; };
struct Espera { EthernetClient cliente; uint32_t desde; };

static ConfigAgenda cfg;
static uint8_t  chave[32];                 // derivada de usuário e senha
static char     sessao[17];                // muda a cada inicialização (hexadecimal)
static uint32_t ultimoCarimbo   = 0;       // instante do último comando aceito
static bool     haCarimbo       = false;
static Falha    falhas[4];                 // erros de senha por endereço
static Espera   espera[2];                 // sobram 1 socket ouvindo e 1 para o NTP

static uint32_t epochBase       = 0;       // segundos UTC no último acerto
static uint32_t millisBase      = 0;       // millis() no último acerto
static uint8_t  fonteHora       = FONTE_NENHUMA;
static bool     janelaInicialAplicada = false;
static uint8_t  comandadosSemHora     = 0;   // relés comandados antes de saber a hora
static uint32_t ultimaChecagemAgenda  = 0;

static EthernetUDP udp;
static bool     ntpAguardando   = false;
static uint32_t ntpInicio       = 0;
static uint32_t ntpIntervalo    = 0;       // 0 = tenta já na primeira volta
static uint32_t ntpCarimbo      = 0;       // identifica a resposta ao NOSSO pedido
static uint8_t  ntpIndice       = 0;
static uint8_t  ntpFalhas       = 0;

static uint8_t  socketEnviando  = MAX_SOCK_NUM;   // vigiado por yield()
static uint32_t inicioEnvio     = 0;

static char req[128];                      // primeira linha do pedido HTTP

EthernetServer servidor(REDE_PORTA);

/*
 * Junta a resposta em blocos antes de enviar. Imprimir direto no cliente gera um
 * pacote TCP por chamada (na V4, a página saía em mais de 500).
 */
class Saida : public Print {
  EthernetClient& c;
  uint32_t inicio;
  uint8_t  n;
  bool     ok;
  uint8_t  buf[192];

public:
  explicit Saida(EthernetClient& cliente) : c(cliente), inicio(millis()), n(0), ok(true) {}
  ~Saida() { descarregar(); }

  size_t write(uint8_t b) override {
    buf[n++] = b;
    if (n == sizeof(buf)) descarregar();
    return 1;
  }
  using Print::write;

  void descarregar() {
    if (n && ok) {
      if (millis() - inicio > ENVIO_TOTAL_MS) {
        ok = false;
      } else {
        inicioEnvio    = millis();
        socketEnviando = c.getSocketNumber();
        ok = c.write(buf, n) == n;
        socketEnviando = MAX_SOCK_NUM;
        if (ok) wdt_reset();
      }
    }
    n = 0;
  }
};

// ═════════════════════════════════════════════════════════════════════════════
// INICIALIZAÇÃO
// ═════════════════════════════════════════════════════════════════════════════

// Depois de um reset por watchdog ele continua ligado, com prazo de 15 ms. Sem
// desligar aqui, logo no começo do boot, a placa reiniciaria para sempre. O
// setup() volta a ligá-lo no final.
void desligarWatchdogNoBoot() __attribute__((naked, used, section(".init3")));
void desligarWatchdogNoBoot() {
  MCUSR = 0;
  wdt_disable();
}

void setup() {
  prepararReles();
  DBG_BEGIN();
  carregarConfig();
  prepararLogin();

  byte mac[] = { REDE_MAC };
  IPAddress ip(REDE_IP), gateway(REDE_GATEWAY), mascara(REDE_MASCARA);
  Ethernet.begin(mac, ip, gateway, gateway, mascara);     // mac, ip, DNS, gateway, máscara
  // Cliente que some no meio do envio (4G, Wi-Fi): desiste em ~6 s, e não em 30 s
  Ethernet.setRetransmissionTimeout(400);
  Ethernet.setRetransmissionCount(3);
  servidor.begin();

  if (Ethernet.hardwareStatus() == EthernetNoHardware) DBGLN(F("ERRO: shield Ethernet nao encontrado"));
  DBG(F("Servidor em http://")); DBG(ip); DBG(':'); DBGLN(REDE_PORTA);

#if USAR_WATCHDOG
  wdt_enable(WDTO_8S);
#endif
}

void loop() {
  wdt_reset();
  tarefaNTP();
  verificarAgenda();
  atenderClientes();
}

// ═════════════════════════════════════════════════════════════════════════════
// RELÉS
// ═════════════════════════════════════════════════════════════════════════════

static uint8_t pinoRele(uint8_t i)   { return pgm_read_byte(&RELES[i].pino); }
static bool    relePulso(uint8_t i)  { return pgm_read_byte(&RELES[i].modo) == MODO_PULSE; }
static bool    releLigado(uint8_t i) { return mem.ligados & (1 << i); }

static uint8_t somaMemoria() {
  return (uint8_t)(0xA5 ^ mem.ligados ^ (mem.ultimoMinuto >> 8) ^ mem.ultimoMinuto);
}

/*
 * O watchdog reinicia só o processador, e o W5100 continua com o IP que demos a
 * ele. Já a falta de energia e o botão de reset apagam o W5100 também. Serve para
 * separar os dois casos, porque a RAM pode resistir a uma queda de poucos segundos.
 */
static bool shieldContinuouLigado() {
  // O cartão SD do shield divide o barramento SPI com o W5100: mantém desligado
  digitalWrite(4, HIGH);
  pinMode(4, OUTPUT);
  digitalWrite(10, HIGH);
  pinMode(10, OUTPUT);
  SPI.begin();
  const uint8_t meuIP[4] = { REDE_IP };
  bool igual = true;
  for (uint8_t i = 0; i < 4; i++) {
    SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE0));
    digitalWrite(10, LOW);
    SPI.transfer(0x0F);              // leitura
    SPI.transfer(0x00);
    SPI.transfer(0x0F + i);          // registradores SIPR0 a SIPR3: o IP da placa
    if (SPI.transfer(0) != meuIP[i]) igual = false;
    digitalWrite(10, HIGH);
    SPI.endTransaction();
  }
  return igual;
}

static bool voltaComoEstava(uint8_t i) {
  return !relePulso(i) && EEPROM.read(EEPROM_VOLTA + i) == COMO_ESTAVA;
}

static EstadoSalvo lerEstadoSalvo(uint8_t i) {
  EstadoSalvo e;
  EEPROM.get(EEPROM_ESTADOS + i * (int)sizeof(e), e);
  if (e.marca != SALVO_LIGADO && e.marca != SALVO_DESLIGADO) e = { SALVO_DESLIGADO, 0 };
  return e;
}

// Só grava para quem pediu para voltar como estava: poupa a EEPROM
static void salvarEstado(uint8_t i) {
  if (!voltaComoEstava(i)) return;
  EstadoSalvo e = { releLigado(i) ? SALVO_LIGADO : SALVO_DESLIGADO,
                    fonteHora == FONTE_NENHUMA ? 0 : agoraUTC() };
  EEPROM.put(EEPROM_ESTADOS + i * (int)sizeof(e), e);
}

void prepararReles() {
  bool memoriaIntacta = mem.marca == MEMORIA_MARCA && mem.soma == somaMemoria();
  if (!memoriaIntacta) {
    mem.marca        = MEMORIA_MARCA;
    mem.ultimoMinuto = MINUTO_NENHUM;
  }
  if (shieldContinuouLigado() && memoriaIntacta) {
    janelaInicialAplicada = true;    // foi só um travamento: o estado guardado já é o certo
  } else {                           // faltou energia: vale a escolha feita no painel
    mem.ligados = 0;
    for (uint8_t i = 0; i < NUM_RELES; i++) {
      if (voltaComoEstava(i) && lerEstadoSalvo(i).marca == SALVO_LIGADO) mem.ligados |= (1 << i);
    }
  }
  for (uint8_t i = 0; i < NUM_RELES; i++) {
    if (relePulso(i)) mem.ligados &= ~(1 << i);        // relé de pulso nunca fica ligado
    // Define o nível antes de virar saída, para o relé não dar um clique
    digitalWrite(pinoRele(i), releLigado(i) ? NIVEL_LIGADO : !NIVEL_LIGADO);
    pinMode(pinoRele(i), OUTPUT);
  }
  mem.soma = somaMemoria();
}

void comandarRele(uint8_t i, bool ligar) {
  uint8_t pino = pinoRele(i);
  DBG(F("Rele ")); DBG(i + 1);
  if (relePulso(i)) {
    if (!ligar) { DBGLN(F(": modo pulso, nada a desligar")); return; }
    // delay() de propósito: a duração do pulso não pode depender da rede
    digitalWrite(pino, NIVEL_LIGADO);
    delay(PULSE_MS);
    digitalWrite(pino, !NIVEL_LIGADO);
    DBGLN(F(": pulso"));
    return;
  }
  digitalWrite(pino, ligar ? NIVEL_LIGADO : !NIVEL_LIGADO);
  if (ligar) mem.ligados |= (1 << i);
  else       mem.ligados &= ~(1 << i);
  mem.soma = somaMemoria();
  if (fonteHora == FONTE_NENHUMA) comandadosSemHora |= (1 << i);
  salvarEstado(i);
  DBGLN(ligar ? F(": ligado") : F(": desligado"));
}

// ═════════════════════════════════════════════════════════════════════════════
// AGENDA
// ═════════════════════════════════════════════════════════════════════════════

void carregarConfig() {
  EEPROM.get(EEPROM_CONFIG, cfg);
  bool tudoNovo = cfg.magic != EEPROM_MAGIC;
  for (uint8_t i = 0; i < NUM_RELES; i++) {
    // Confere uma a uma: ao acrescentar um relé, as agendas antigas continuam
    if (tudoNovo || !agendaValida(cfg.ag[i])) cfg.ag[i] = { 0, 18, 0, 23, 0 };
  }
  cfg.magic = EEPROM_MAGIC;
  EEPROM.put(EEPROM_CONFIG, cfg);    // put() só grava os bytes que mudaram
}

static uint16_t minutoAtual() {
  uint8_t h, m, s;
  dividirHora(agoraUTC(), FUSO_SEGUNDOS, h, m, s);
  return minutosDoDia(h, m);
}

// Se agora está dentro do período agendado, liga o relé
void aplicarJanela(uint8_t i) {
  const Agenda& a = cfg.ag[i];
  if (!a.ativo || relePulso(i) || fonteHora == FONTE_NENHUMA) return;
  if (dentroDaJanela(minutoAtual(), minutosDoDia(a.hLig, a.mLig), minutosDoDia(a.hDes, a.mDes))) {
    comandarRele(i, true);
  }
}

// A energia voltou e agora sabemos a hora: o que a agenda faria com este relé?
static void retomarAgenda(uint8_t i) {
  bool ligar;
  if (!voltaComoEstava(i)) aplicarJanela(i);
  else if (agendaMudouDepois(cfg.ag[i], agoraUTC(), FUSO_SEGUNDOS, lerEstadoSalvo(i).quando, ligar)) {
    comandarRele(i, ligar);
  }
}

void verificarAgenda() {
  if (fonteHora == FONTE_NENHUMA || millis() - ultimaChecagemAgenda < 500) return;
  ultimaChecagemAgenda = millis();

  for (uint16_t n = minutosPendentes(mem.ultimoMinuto, minutoAtual()); n; n--) {
    mem.ultimoMinuto = (mem.ultimoMinuto + 1) % MINUTOS_POR_DIA;
    mem.soma = somaMemoria();        // antes de agir: um reset agora não repete o pulso
    for (uint8_t i = 0; i < NUM_RELES; i++) {
      const Agenda& a = cfg.ag[i];
      if (!a.ativo) continue;
      if (mem.ultimoMinuto == minutosDoDia(a.hLig, a.mLig))      comandarRele(i, true);
      else if (mem.ultimoMinuto == minutosDoDia(a.hDes, a.mDes)) comandarRele(i, false);
    }
  }
}

// ═════════════════════════════════════════════════════════════════════════════
// HORA (NTP, com o navegador de reserva)
// ═════════════════════════════════════════════════════════════════════════════

uint32_t agoraUTC() {
  // Avança a base uma vez por dia: a hora continua certa quando millis() estoura
  while (millis() - millisBase >= 86400000UL) {
    millisBase += 86400000UL;
    epochBase  += 86400UL;
  }
  return epochBase + (millis() - millisBase) / 1000UL;
}

void definirHora(uint32_t utc, uint8_t fonte) {
  bool primeira = fonteHora == FONTE_NENHUMA;
  epochBase  = utc;
  millisBase = millis();
  fonteHora  = fonte;
  if (!primeira) return;
  for (uint8_t i = 0; i < NUM_RELES; i++) {
    // Quem já recebeu um comando desde que a placa ligou fica como a pessoa deixou
    if (comandadosSemHora & (1 << i)) salvarEstado(i);
    else if (!janelaInicialAplicada)  retomarAgenda(i);
  }
  janelaInicialAplicada = true;
}

// Máquina de dois passos: pede a hora e, nas voltas seguintes do loop, vê se chegou
void tarefaNTP() {
  if (!ntpAguardando) {
    if (millis() - ntpInicio >= ntpIntervalo) pedirNTP();
    return;
  }
  if (udp.parsePacket() >= 48 && lerRespostaNTP()) {
    ntpFalhas    = 0;
    ntpIntervalo = NTP_RESYNC_MS;
  } else if (millis() - ntpInicio < NTP_TIMEOUT_MS) {
    return;                          // ainda dá tempo de chegar
  } else {
    DBGLN(F("NTP: sem resposta"));
    falhouNTP();
  }
  udp.stop();
  ntpAguardando = false;
}

void falhouNTP() {
  if (ntpFalhas < 255) ntpFalhas++;
  ntpIndice    = (ntpIndice + 1) % NTP_QTD;
  ntpIntervalo = ntpFalhas <= NTP_RAPIDAS ? NTP_RETRY_RAPIDO : NTP_RETRY_MS;
  // Sem NTP há muito tempo, o relógio da placa deriva: volta a aceitar o navegador
  if (ntpFalhas >= NTP_DESISTE && fonteHora == FONTE_NTP) fonteHora = FONTE_NAVEGADOR;
}

void pedirNTP() {
  ntpInicio = millis();
  IPAddress alvo(pgm_read_byte(&NTP_IPS[ntpIndice][0]), pgm_read_byte(&NTP_IPS[ntpIndice][1]),
                 pgm_read_byte(&NTP_IPS[ntpIndice][2]), pgm_read_byte(&NTP_IPS[ntpIndice][3]));
  uint8_t pkt[48];
  memset(pkt, 0, sizeof(pkt));
  pkt[0] = 0x23;                     // versão 4, modo cliente
  // O servidor devolve estes 8 bytes na resposta: é como sabemos que ela é nossa
  ntpCarimbo = micros() ^ ((uint32_t)analogRead(A0) << 22);
  memcpy(&pkt[40], &ntpCarimbo, 4);
  memcpy(&pkt[44], sessao, 4);

  ntpAguardando = udp.begin(NTP_PORTA_LOCAL) && udp.beginPacket(alvo, 123) &&
                  udp.write(pkt, sizeof(pkt)) == sizeof(pkt) && udp.endPacket();
  if (!ntpAguardando) {              // sem socket livre ou sem rota até o roteador
    udp.stop();
    DBGLN(F("NTP: pedido nao enviado"));
    falhouNTP();
  }
}

bool lerRespostaNTP() {
  uint8_t pkt[48];
  udp.read(pkt, sizeof(pkt));
  if (memcmp(&pkt[24], &ntpCarimbo, 4) != 0 || memcmp(&pkt[28], sessao, 4) != 0) return false;
  if ((pkt[0] & 0x07) != 4 || (pkt[0] >> 6) == 3 || pkt[1] == 0) return false;   // não sincronizado
  uint32_t seg1900 = ((uint32_t)pkt[40] << 24) | ((uint32_t)pkt[41] << 16) |
                     ((uint32_t)pkt[42] << 8)  |  (uint32_t)pkt[43];
  definirHora(ntpParaUnix(seg1900), FONTE_NTP);
  DBG(F("NTP: hora certa, minuto do dia ")); DBGLN(minutoAtual());
  return true;
}

// ═════════════════════════════════════════════════════════════════════════════
// LOGIN
// ═════════════════════════════════════════════════════════════════════════════

static void paraHex(const uint8_t* dados, uint8_t n, char* texto) {
  for (uint8_t i = 0; i < n; i++) {
    uint8_t a = dados[i] >> 4, b = dados[i] & 15;
    *texto++ = (char)(a < 10 ? '0' + a : 'a' - 10 + a);
    *texto++ = (char)(b < 10 ? '0' + b : 'a' - 10 + b);
  }
  *texto = '\0';
}

void prepararLogin() {
  {
    char credencial[sizeof(USUARIO ":" SENHA)];
    strcpy_P(credencial, PSTR(USUARIO ":" SENHA));
    derivarChave(credencial, chave);
  }
  // A sessão nunca se repete, porque inclui um contador de partidas na EEPROM. O
  // ruído das entradas analógicas soltas a torna também imprevisível.
  uint32_t partidas;
  EEPROM.get(EEPROM_PARTIDAS, partidas);
  partidas++;
  EEPROM.put(EEPROM_PARTIDAS, partidas);

  Sha256 s;
  uint8_t r[32];
  s.iniciar();
  s.somar(chave, sizeof(chave));
  s.somar(&partidas, sizeof(partidas));
  for (uint8_t i = 0; i < 64; i++) {
    uint16_t ruido = analogRead(A0 + (i & 3)) ^ (uint16_t)micros();
    s.somar(&ruido, sizeof(ruido));
  }
  s.terminar(r);
  paraHex(r, 8, sessao);
}

static Falha* acharFalha(uint32_t ip) {
  for (uint8_t i = 0; i < 4; i++) if (falhas[i].erros && falhas[i].ip == ip) return &falhas[i];
  return nullptr;
}

static void registrarFalha(uint32_t ip) {
  Falha* f = acharFalha(ip);
  if (!f) {                          // usa uma vaga livre ou a mais antiga
    f = &falhas[0];
    for (uint8_t i = 0; i < 4; i++) {
      if (!falhas[i].erros) { f = &falhas[i]; break; }
      if ((int32_t)(falhas[i].quando - f->quando) < 0) f = &falhas[i];
    }
    f->ip = ip;
    f->erros = 0;
  }
  if (f->erros < 255) f->erros++;
  f->quando = millis();
}

// Separa "cmd&n=...&c=...&k=..." e confere a assinatura
static Acesso autorizar(EthernetClient& cliente, char* cmd) {
  uint32_t ip = cliente.remoteIP();
  Falha* f = acharFalha(ip);
  if (f && f->erros >= ERROS_ATE_BLOQUEIO && millis() - f->quando < BLOQUEIO_MS) return ACESSO_BLOQUEADO;

  char* n = strstr_P(cmd, PSTR("&n="));
  char* c = n ? strstr_P(n, PSTR("&c=")) : nullptr;
  char* k = c ? strstr_P(c, PSTR("&k=")) : nullptr;
  if (!k) return ACESSO_INVALIDO;
  *n = *c = *k = '\0';
  n += 3; c += 3; k += 3;
  uint32_t carimbo;
  if (strlen(cmd) > 20 || strlen(k) != 32 || strlen(c) > 10 || !lerUint32(c, carimbo)) return ACESSO_INVALIDO;
  if (strcmp(n, sessao) != 0 || !carimboValido(carimbo, ultimoCarimbo, haCarimbo, millis())) return ACESSO_VENCIDO;

  char msg[16 + 1 + 10 + 1 + 20 + 1];
  strcpy(msg, sessao);
  strcat_P(msg, PSTR(":")); strcat(msg, c);
  strcat_P(msg, PSTR(":")); strcat(msg, cmd);
  uint8_t r[32];
  char certa[33];
  hmacSha256(chave, msg, (uint16_t)strlen(msg), r);
  paraHex(r, 16, certa);

  uint8_t diferenca = 0;             // compara tudo, sem parar no primeiro erro
  for (uint8_t i = 0; i < 32; i++) diferenca |= (uint8_t)(certa[i] ^ k[i]);
  if (diferenca) {
    registrarFalha(ip);
    DBG(F("Assinatura errada de ")); DBGLN(cliente.remoteIP());
    return ACESSO_NEGADO;
  }
  if (f) f->erros = 0;
  ultimoCarimbo = carimbo;
  haCarimbo = true;
  return ACESSO_OK;
}

// ═════════════════════════════════════════════════════════════════════════════
// SERVIDOR HTTP
// ═════════════════════════════════════════════════════════════════════════════

/*
 * O núcleo do Arduino chama yield() enquanto a biblioteca Ethernet espera para
 * enviar. Se o cliente parou de receber, fecha o socket: a espera termina e o
 * resto da casa continua funcionando.
 */
void yield() {
  if (socketEnviando < MAX_SOCK_NUM && millis() - inicioEnvio > ENVIO_BLOCO_MS) {
    uint8_t s = socketEnviando;
    socketEnviando = MAX_SOCK_NUM;
    SPI.beginTransaction(SPI_ETHERNET_SETTINGS);
    W5100.execCmdSn(s, Sock_CLOSE);
    SPI.endTransaction();
    DBGLN(F("Cliente parou de receber: conexao encerrada"));
  }
}

// Atende quem já mandou dados e fecha quem abriu a conexão e ficou calado
void atenderClientes() {
  if (haCarimbo && carimboDispensavel(ultimoCarimbo, millis())) haCarimbo = false;

  EthernetClient novo = servidor.accept();
  if (novo) {
    Espera* vaga = &espera[0];
    for (uint8_t i = 0; i < 2; i++) {
      if (!espera[i].cliente) { vaga = &espera[i]; break; }
      if ((int32_t)(espera[i].desde - vaga->desde) < 0) vaga = &espera[i];
    }
    if (vaga->cliente) encerrar(vaga->cliente, false);
    vaga->cliente = novo;
    vaga->desde   = millis();
  }
  for (uint8_t i = 0; i < 2; i++) {
    EthernetClient& c = espera[i].cliente;
    if (!c) continue;
    if (c.available()) {
      if (lerPedido(c)) responder(c);
      encerrar(c, true);
    } else if (!c.connected() || millis() - espera[i].desde > ESPERA_CLIENTE_MS) {
      encerrar(c, false);
    }
  }
}

void encerrar(EthernetClient& c, bool respondeu) {
  wdt_reset();
  if (respondeu) {
    // Espera o cliente confirmar que recebeu tudo; sem isso o fim da página se perde
    uint32_t t = millis();
    while (c.connected() && c.availableForWrite() < (int)W5100.SSIZE && millis() - t < 3000) delay(1);
  }
  c.setConnectionTimeout(respondeu ? 200 : 0);
  c.stop();
  wdt_reset();
}

// Lê a primeira linha em req e descarta os cabeçalhos que já chegaram
bool lerPedido(EthernetClient& c) {
  uint8_t  n = 0;
  uint32_t t = millis();
  bool     fim = false;
  while (!fim && millis() - t < LEITURA_MS) {
    int b = c.read();
    if (b < 0) { if (!c.connected()) return false; continue; }
    if (b == '\n') fim = true;
    else if (n < sizeof(req) - 1) req[n++] = (char)b;
    else { n = 0; fim = true; }      // linha longa demais: vira pedido inválido
  }
  if (!fim) return false;
  req[n] = '\0';
  uint8_t lixo[32];
  for (uint8_t i = 0; i < 64 && c.available(); i++) c.read(lixo, sizeof(lixo));
  return true;
}

static void cabecalho(Saida& o, const __FlashStringHelper* situacao, const __FlashStringHelper* tipo) {
  o.print(F("HTTP/1.1 ")); o.print(situacao);
  o.print(F("\r\nContent-Type: ")); o.print(tipo);
  o.print(F("\r\nCache-Control: no-store\r\nConnection: close\r\n"));
}

static void erro(Saida& o, const __FlashStringHelper* situacao) {
  cabecalho(o, situacao, F("application/json"));
  o.print(F("\r\n{\"erro\":\"")); o.print(situacao); o.print(F("\"}"));
}

// Dados para o navegador assinar: sessão, relógio e o último instante aceito
static void enviarSessao(Saida& o, const __FlashStringHelper* situacao) {
  cabecalho(o, situacao, F("application/json"));
  o.print(F("\r\n{\"n\":\"")); o.print(sessao);
  o.print(F("\",\"c\":"));     o.print(millis());
  o.print(F(",\"u\":"));       o.print(ultimoCarimbo);
  o.print('}');
}

static void dois(Saida& o, uint8_t v) {
  o.print((char)('0' + v / 10));
  o.print((char)('0' + v % 10));
}

static void enviarEstado(Saida& o) {
  uint8_t h = 0, m = 0, s = 0;
  if (fonteHora != FONTE_NENHUMA) dividirHora(agoraUTC(), FUSO_SEGUNDOS, h, m, s);
  cabecalho(o, F("200 OK"), F("application/json; charset=utf-8"));
  o.print(F("\r\n{\"t\":\""));
  dois(o, h); o.print(':'); dois(o, m); o.print(':'); dois(o, s);
  o.print(F("\",\"f\":")); o.print(fonteHora);
  o.print(F(",\"r\":["));
  for (uint8_t i = 0; i < NUM_RELES; i++) {
    const Agenda& a = cfg.ag[i];
    if (i) o.print(',');
    o.print(F("{\"n\":\""));
    for (uint8_t j = 0; j < sizeof(RELES[0].nome); j++) {
      char x = (char)pgm_read_byte(&RELES[i].nome[j]);
      if (!x) break;
      if (x == '"' || x == '\\') o.print('\\');
      o.print(x);
    }
    o.print(F("\",\"m\":"));     o.print(relePulso(i) ? 1 : 0);
    o.print(F(",\"e\":"));       o.print(releLigado(i) ? 1 : 0);
    o.print(F(",\"p\":"));       o.print(voltaComoEstava(i) ? 1 : 0);
    o.print(F(",\"a\":\""));     o.print(a.ativo);
    o.print('-'); dois(o, a.hLig); dois(o, a.mLig);
    o.print('-'); dois(o, a.hDes); dois(o, a.mDes);
    o.print(F("\"}"));
  }
  o.print(F("]}"));
}

static void enviarPagina(Saida& o) {
  cabecalho(o, F("200 OK"), F("text/html; charset=utf-8"));
  o.print(F("Content-Encoding: gzip\r\nContent-Length: "));
  o.print(sizeof(PAGINA_GZ));
  o.print(F("\r\n\r\n"));
  for (uint16_t i = 0; i < sizeof(PAGINA_GZ); i++) o.write(pgm_read_byte(&PAGINA_GZ[i]));
}

// Executa um comando já autorizado. false = comando desconhecido ou inválido
static bool executar(const char* cmd) {
  if (strcmp_P(cmd, PSTR("status")) == 0) return true;

  if (cmd[0] == 't' && cmd[1] == '=') {          // hora do navegador
    uint32_t ts;
    if (!lerUint32(cmd + 2, ts) || ts < 1704067200UL) return false;   // antes de 2024
    if (fonteHora != FONTE_NTP) definirHora(ts, FONTE_NAVEGADOR);
    return true;
  }

  if (cmd[0] == '\0') return false;
  uint8_t i = (uint8_t)(cmd[1] - '1');           // relé 1, 2, 3...
  if (i >= NUM_RELES) return false;
  if ((cmd[0] == 'l' || cmd[0] == 'd') && cmd[2] == '\0') {
    comandarRele(i, cmd[0] == 'l');
    return true;
  }
  if (cmd[0] == 's' && cmd[2] == '=' && parseAgenda(cmd + 3, cfg.ag[i])) {
    EEPROM.put(EEPROM_CONFIG, cfg);
    aplicarJanela(i);                            // já está no período? liga agora
    salvarEstado(i);
    return true;
  }
  // Se faltar energia: p1=0 volta desligado, p1=1 volta como estava
  if (cmd[0] == 'p' && cmd[2] == '=' && (cmd[3] == '0' || cmd[3] == '1') && cmd[4] == '\0' && !relePulso(i)) {
    EEPROM.update(EEPROM_VOLTA + i, cmd[3] == '1' ? COMO_ESTAVA : 0);
    salvarEstado(i);
    return true;
  }
  return false;
}

void responder(EthernetClient& c) {
  Saida o(c);
  if (strncmp_P(req, PSTR("GET "), 4) != 0) { erro(o, F("405 Method Not Allowed")); return; }

  char* caminho = req + 4;
  char* fim = strchr(caminho, ' ');
  if (fim) *fim = '\0';
  if (strcmp_P(caminho, PSTR("/")) == 0)       { enviarPagina(o); return; }
  if (strncmp_P(caminho, PSTR("/?"), 2) != 0)  { erro(o, F("404 Not Found")); return; }

  char* cmd = caminho + 2;
  if (strcmp_P(cmd, PSTR("n")) == 0)           { enviarSessao(o, F("200 OK")); return; }

  switch (autorizar(c, cmd)) {
    case ACESSO_OK:
      if (executar(cmd)) enviarEstado(o);
      else               erro(o, F("400 Bad Request"));
      break;
    case ACESSO_VENCIDO:   enviarSessao(o, F("409 Conflict"));     break;
    case ACESSO_NEGADO:    erro(o, F("401 Unauthorized"));         break;
    case ACESSO_BLOQUEADO: erro(o, F("429 Too Many Requests"));    break;
    default:               erro(o, F("400 Bad Request"));          break;
  }
}
