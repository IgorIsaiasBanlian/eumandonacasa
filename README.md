<p align="center">
  <img src="docs/imagens/capa.png" alt="Painel do Eu Mando na Casa aberto no computador e no celular, com o relé Quarto ligado">
</p>

<h1 align="center">Eu Mando na Casa</h1>

<p align="center">
  Ligue, desligue e agende os aparelhos da sua casa pelo navegador, sem nuvem e sem aplicativo.<br>
  A página, o login e a agenda ficam dentro do próprio Arduino.
</p>

<p align="center">
  <a href="LICENSE"><img src="https://img.shields.io/badge/licen%C3%A7a-GPL--3.0--only-2563eb" alt="Licença GPL-3.0-only"></a>
  <img src="https://img.shields.io/badge/vers%C3%A3o-5.1-16a34a" alt="Versão 5.1">
  <img src="https://img.shields.io/badge/Arduino-Uno-00878f?logo=arduino&logoColor=white" alt="Arduino Uno">
  <img src="https://img.shields.io/badge/Ethernet-W5100-475569" alt="Shield Ethernet W5100">
</p>

<p align="center">
  <img src="docs/imagens/demo.gif" width="720" alt="Demonstração: login, ligar a Garagem, agendar o Quarto, escolher como ele volta se faltar energia e trocar para o tema escuro">
</p>

## Recursos

- **De 1 a 8 relés**, cada um em modo liga/desliga ou pulso (portão, campainha).
- **Agendamento diário** por relé, inclusive atravessando a meia-noite. A agenda sobrevive a quedas de energia.
- **Você escolhe, no painel, como cada relé volta** quando falta energia: desligado ou como estava.
- **Hora automática** pelos servidores do NTP.br, com o relógio do navegador como reserva.
- **Login sem enviar a senha:** cada comando é assinado e não pode ser reaproveitado por quem escuta a rede.
- **Acesso de dentro e de fora de casa**, direto pelo navegador.
- **Recuperação automática:** se algo travar, a placa reinicia sozinha e os relés voltam como estavam.
- **Interface responsiva**, com tema claro e escuro.

## Telas

| Tema claro | Tema escuro |
| :---: | :---: |
| <img src="docs/imagens/painel-claro.png" alt="Painel no tema claro"> | <img src="docs/imagens/painel-escuro.png" alt="Painel no tema escuro"> |

| Login | Celular (claro) | Celular (escuro) |
| :---: | :---: | :---: |
| <img src="docs/imagens/login.png" width="440" alt="Tela de login"> | <img src="docs/imagens/celular-claro.png" width="190" alt="Painel no celular, tema claro"> | <img src="docs/imagens/celular-escuro.png" width="190" alt="Painel no celular, tema escuro"> |

## O que você precisa

- Arduino **Uno** (o mesmo código também compila no Mega)
- Shield Ethernet com chip **W5100**
- Módulos relé de 5 V, um por aparelho
- Cabo de rede até o roteador
- [Arduino IDE](https://www.arduino.cc/en/software) com a biblioteca **Ethernet** 2.0 ou mais nova

### Ligações

| Arduino | Módulo relé |
| --- | --- |
| D8 | Entrada do relé **Quarto** |
| D9 | Entrada do relé **Garagem** |
| 5V | VCC dos módulos |
| GND | GND dos módulos |

O shield Ethernet usa os pinos D4 e D10 a D13 (no Mega, D4, D10 e D50 a D53). Deixe-os livres.

> [!WARNING]
> Os contatos do relé podem chavear 127/220 V. Desligue o disjuntor antes de mexer na fiação, respeite a corrente máxima do módulo e, se não tiver experiência com rede elétrica, chame um eletricista.

## Instalação

1. Baixe o projeto:

   ```bash
   git clone https://github.com/IgorIsaiasBanlian/eumandonacasa.git
   ```

2. Na pasta `TrueExpert_RemoteAutomation_V5`, copie `segredos.exemplo.h` com o nome **`segredos.h`**.
3. Abra o `segredos.h`, **troque a senha** e ajuste a rede.
4. Abra `TrueExpert_RemoteAutomation_V5.ino` no Arduino IDE, escolha a placa e a porta em **Ferramentas** e clique em **Carregar**.
5. Acesse `http://192.168.1.99` (ou o IP que você configurou). O endereço também aparece no Monitor Serial, em 9600 baud.

O sketch não compila com a senha de exemplo nem com a antiga `senha123`. O `segredos.h` está no `.gitignore`, então não vai para o GitHub se você usar o Git. Se enviar arquivos pelo site, deixe-o de fora.

### Vindo da V4

A agenda salva é mantida. Mude só a senha e a rede no `segredos.h`, e os nomes e pinos na tabela de relés. Quem automatizou comandos pela URL precisa adotar a [nova API](#api-http).

## Configuração

### `segredos.h`

| Constante | Exemplo | Para que serve |
| --- | --- | --- |
| `USUARIO`, `SENHA` | `admin`, *a sua* | Login. Mínimo de 8 caracteres; use 12 ou mais se for acessar de fora |
| `REDE_IP` | `192, 168, 1, 99` | IP fixo do Arduino |
| `REDE_GATEWAY` | `192, 168, 1, 1` | IP do roteador, necessário para a hora e o acesso externo |
| `REDE_MASCARA` | `255, 255, 255, 0` | Máscara da rede |
| `REDE_PORTA` | `80` | Porta da página |
| `REDE_MAC` | `0x90, 0xA2, ...` | Endereço físico, único por aparelho na rede |

### Relés

Cada relé é uma linha no início do `.ino`. Para ter mais um, acrescente uma linha; a página se ajusta sozinha:

```cpp
static const Rele RELES[] PROGMEM = {
  { 8, MODO_TOGGLE, "Quarto"  },
  { 9, MODO_TOGGLE, "Garagem" },
  { 7, MODO_PULSE,  "Portão"  },
};
```

| Constante | Padrão | Para que serve |
| --- | --- | --- |
| `NIVEL_LIGADO` | `HIGH` | Use `LOW` se o seu módulo liga em nível baixo (relé funcionando invertido) |
| `PULSE_MS` | `200` | Duração do pulso, em milissegundos |
| `FUSO_SEGUNDOS` | `-3 h` | Fuso horário (Brasília) |
| `DEBUG_SERIAL` | `1` | `0` desliga o Monitor Serial e economiza memória |
| `USAR_WATCHDOG` | `1` | `0` desliga o reinício automático em caso de travamento |

### Memória

| Placa | Flash usada | RAM estática |
| --- | --- | --- |
| Uno | 30.446 de 32.256 bytes (94%) | 789 de 2.048 bytes |
| Uno, com `DEBUG_SERIAL 0` | 28.984 de 32.256 bytes (90%) | 606 de 2.048 bytes |
| Mega | 31.398 de 253.952 bytes (12%) | 825 de 8.192 bytes |

Medido com avr-gcc 7.3 e a biblioteca Ethernet 2.0.2. Com 8 relés, o Uno usa cerca de 95% da flash.

## Acesso de fora de casa

1. No roteador, crie um redirecionamento de porta TCP: por exemplo, a porta externa **8080** para `192.168.1.99`, porta **80**.
2. Descubra o seu IP público ou configure um DNS dinâmico no roteador, para não depender de um IP que muda.
3. Pelo 4G do celular, acesse `http://seu-endereco:8080`.

Se não abrir, a sua operadora pode usar CGNAT, em que várias casas dividem o mesmo IP. Peça a ela um IP público.

> [!TIP]
> Se o seu roteador oferecer VPN (WireGuard, por exemplo), prefira esse caminho: ele criptografa tudo e não deixa a porta exposta. É uma recomendação, não uma exigência.

## Segurança

O Uno não tem memória para HTTPS. A V5 compensa parte disso:

| Situação | V4 | V5 |
| --- | --- | --- |
| Alguém captura o tráfego | Recupera a senha | Não vê a senha; pode tentar adivinhá-la se for fraca |
| Repetir um comando capturado | Funciona | Recusado |
| Tentar várias senhas | Sem limite | 5 erros por endereço e depois 1 tentativa a cada 30 s |
| Conexões paradas ou lentas | Travam a placa | São encerradas |

O que ela **não** resolve:

- O estado dos relés e a agenda trafegam sem criptografia.
- Quem controla a rede no caminho (um Wi-Fi público malicioso, por exemplo) pode adulterar a página e roubar a senha. Para esse risco, só a VPN protege.

Use uma senha longa e que você não usa em outro lugar. As versões 2.1 e 3 aceitam comandos **sem login**: não as exponha à internet.

## Como funciona

```mermaid
flowchart LR
    N["Navegador"] <-- "comandos assinados" --> A["Arduino + W5100"]
    T["NTP.br"] -- "hora" --> A
    A <-- "agenda" --> E[("EEPROM")]
    A -- "D8" --> Q["Relé Quarto"]
    A -- "D9" --> G["Relé Garagem"]
```

- **Falta de energia:** cada relé volta desligado (padrão) ou como estava, conforme a opção no painel. O botão de reset conta como falta de energia.
- **Agenda depois da queda:** com "como estava", vale o que aconteceu por último, a agenda ou o seu comando. Se o horário de desligar passou com a casa sem luz, o relé desliga assim que a placa acerta a hora. Com "desligado", o relé liga se a hora atual estiver dentro do período agendado.
- **Travamento:** a placa reinicia sozinha, e os relés voltam como estavam, seja qual for a opção.
- **Salvar uma agenda** já dentro do período liga o relé na hora. Ao desativar uma agenda com o relé ligado, a página pergunta se deve desligá-lo.
- **Sem internet:** a página continua funcionando na rede local, e o navegador fornece a hora.

### API HTTP

Todas as rotas usam `GET` e respondem em JSON (menos a página).

| Rota | O que faz |
| --- | --- |
| `/` | Entrega a página |
| `/?n` | Devolve a sessão `n`, o relógio `c` e o último instante aceito `u` |
| `/?status` | Estado dos relés, hora e agendas |
| `/?l1`, `/?d1` | Liga ou desliga o relé 1 (e assim por diante) |
| `/?s1=1-1830-2300` | Agenda o relé 1: ativa, liga 18:30, desliga 23:00 |
| `/?p1=1`, `/?p1=0` | Se faltar energia, o relé 1 volta como estava ou desligado |
| `/?t=<epoch>` | Acerta a hora, se o NTP não estiver funcionando |

Da terceira linha em diante, o comando precisa terminar com `&n=<sessão>&c=<instante>&k=<assinatura>`. A chave é o SHA-256 de `usuario:senha`, reaplicado até somar 256 vezes. A assinatura são os 32 primeiros dígitos hexadecimais do HMAC-SHA256 de `sessão:instante:comando`.

Para usar em scripts, há um exemplo pronto:

```bash
python3 ferramentas/comando.py http://192.168.1.99 admin l1
```

| Código | Significado |
| --- | --- |
| `200` | Feito; a resposta traz o estado atual |
| `400` | Comando inválido |
| `401` | Usuário ou senha incorretos |
| `409` | Sessão ou instante vencidos; a resposta traz os novos |
| `429` | Muitos erros deste endereço; aguarde 30 segundos |

## Estrutura do repositório

| Pasta | Conteúdo |
| --- | --- |
| `TrueExpert_RemoteAutomation_V5/` | Versão atual |
| `TrueExpert_RemoteAutomation_V4/`, `..._V3/`, `RoboCore_Remote_AutomationV2_1/` | Versões anteriores |
| `ferramentas/` | Página em HTML legível, gerador do `pagina.h` e cliente de linha de comando |
| `testes/` | Testes da agenda, da hora e da assinatura, que rodam no PC |
| `docs/imagens/` | Imagens deste README |

Para mudar a página, edite `ferramentas/pagina.html` e rode `python3 ferramentas/gerar_pagina.py`. Para testar a lógica:

```bash
g++ -std=gnu++11 -o teste testes/teste_logica.cpp && ./teste
```

## Versões

| Versão | Destaques |
| --- | --- |
| **5.1** (atual) | Escolha, no painel, de como cada relé volta quando falta energia |
| 5.0 | Comandos assinados, até 8 relés, recuperação de travamentos, agenda mais confiável, página comprimida |
| 4.0 | Agendamento, hora por NTP, token em todos os comandos |
| 3.0 | Interface nova embutida no Arduino, login, tema escuro |
| 2.1 (legado) | Base original, com CSS, JS e imagens hospedados à parte |

## Contribuindo

Encontrou um problema ou tem uma ideia? Abra uma [issue](https://github.com/IgorIsaiasBanlian/eumandonacasa/issues). Para enviar código, faça um fork, crie uma branch e abra um pull request dizendo em qual placa você testou.

## Licença

Copyright © 2026 Igor Isaias Banlian.

Distribuído exclusivamente sob a **GNU General Public License, versão 3** (`GPL-3.0-only`). Você pode usar, estudar, modificar e redistribuir, desde que mantenha a mesma licença e ofereça o código-fonte. Não há garantia de nenhum tipo. O texto completo está em [LICENSE](LICENSE).

**Exceção:** os arquivos da pasta `RoboCore_Remote_AutomationV2_1/` vêm do projeto de exemplo da [RoboCore](https://www.robocore.net) ou derivam dele. Os direitos são dos respectivos autores, e a GPL acima não se aplica a eles.
