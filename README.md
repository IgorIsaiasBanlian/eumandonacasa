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
  <img src="https://img.shields.io/badge/vers%C3%A3o-4.0-16a34a" alt="Versão 4.0">
  <img src="https://img.shields.io/badge/Arduino-Uno%20%7C%20Mega-00878f?logo=arduino&logoColor=white" alt="Arduino Uno ou Mega">
  <img src="https://img.shields.io/badge/Ethernet-W5100-475569" alt="Shield Ethernet W5100">
</p>

<p align="center">
  <img src="docs/imagens/demo.gif" width="720" alt="Demonstração: login, ligar o relé Quarto, salvar um agendamento e trocar para o tema escuro">
</p>

## Recursos

- **Dois relés** ("Quarto" e "Garagem"), em modo liga/desliga ou pulso.
- **Agendamento diário** por relé, inclusive atravessando a meia-noite. A agenda fica na EEPROM e sobrevive a quedas de energia.
- **Hora automática** pelos servidores do NTP.br, com o relógio do navegador como reserva.
- **Login** exigido em todos os comandos.
- **Interface responsiva**, com tema claro e escuro.
- **Funciona na rede local**, sem depender de servidor externo.

## Telas

| Tema claro | Tema escuro |
| :---: | :---: |
| <img src="docs/imagens/painel-claro.png" alt="Painel no tema claro"> | <img src="docs/imagens/painel-escuro.png" alt="Painel no tema escuro"> |

| Login | Celular (claro) | Celular (escuro) |
| :---: | :---: | :---: |
| <img src="docs/imagens/login.png" width="440" alt="Tela de login"> | <img src="docs/imagens/celular-claro.png" width="190" alt="Painel no celular, tema claro"> | <img src="docs/imagens/celular-escuro.png" width="190" alt="Painel no celular, tema escuro"> |

## O que você precisa

- Arduino **Uno** ou **Mega**
- Shield Ethernet com chip **W5100**
- Dois módulos relé de 5 V acionados em **nível alto**
- Cabo de rede até o roteador
- [Arduino IDE](https://www.arduino.cc/en/software)

### Ligações

| Arduino | Módulo relé |
| --- | --- |
| D8 | Entrada do relé **Quarto** |
| D9 | Entrada do relé **Garagem** |
| 5V | VCC dos dois módulos |
| GND | GND dos dois módulos |

O shield Ethernet usa os pinos D10 a D13 no Uno e D10 e D50 a D52 no Mega. Deixe-os livres, assim como o D4, que é do cartão SD.

> [!WARNING]
> Os contatos do relé podem chavear 127/220 V. Desligue o disjuntor antes de mexer na fiação, respeite a corrente máxima do módulo e, se não tiver experiência com rede elétrica, chame um eletricista.

> [!NOTE]
> Muitos módulos à venda são acionados em nível **baixo**. Com eles, o relé funciona invertido: liga quando a página mostra "Desligado".

## Instalação

1. Baixe o projeto:

   ```bash
   git clone https://github.com/IgorIsaiasBanlian/eumandonacasa.git
   ```

2. Abra `TrueExpert_RemoteAutomation_V4.ino` no Arduino IDE. Se o IDE pedir para criar uma pasta com o nome do sketch, aceite.
3. Ajuste a [rede](#configuração) e **[troque a senha](#trocar-usuário-e-senha)**.
4. Escolha a placa e a porta em **Ferramentas** e clique em **Carregar**. Se faltar a biblioteca **Ethernet**, instale-a pelo Gerenciador de Bibliotecas.
5. Abra o Monitor Serial em 9600 baud. O endereço aparece na inicialização.
6. Acesse `http://192.168.1.99` (ou o IP que você configurou) no navegador.

O usuário e a senha de fábrica são `admin` e `senha123`. Eles são públicos, então servem só para o primeiro teste.

## Configuração

Tudo fica no início do arquivo `.ino`:

| Constante | Padrão | Para que serve |
| --- | --- | --- |
| `IP_ADDR` | `192.168.1.99` | IP fixo do Arduino |
| `GATEWAY` | `192.168.1.1` | IP do roteador, necessário para acertar a hora |
| `SUBNET` | `255.255.255.0` | Máscara da rede |
| `HTTP_PORT` | `80` | Porta da página |
| `MAC_ADDR` | `90:A2:DA:00:9B:36` | Endereço físico, único por aparelho na rede |
| `LABEL_2`, `LABEL_3` | `Quarto`, `Garagem` | Nomes exibidos (até 19 bytes) |
| `PIN_RELE_2`, `PIN_RELE_3` | `8`, `9` | Pinos dos relés |
| `MODO_RELE_2`, `MODO_RELE_3` | `MODO_TOGGLE` | `MODO_PULSE` para portões e campainhas |
| `PULSE_MS` | `200` | Duração do pulso, em milissegundos |
| `FUSO_SEGUNDOS` | `-3 h` | Fuso horário (Brasília) |
| `DEBUG_SERIAL` | `1` | `0` desliga o Monitor Serial e libera cerca de 2 KB |

### Trocar usuário e senha

1. Abra o console do navegador (F12) e cole o código abaixo com os seus dados:

   ```js
   function xorCifrar(t, k) {
     let s = [];
     for (let i = 0; i < t.length; i++) s.push(t.charCodeAt(i) ^ k.charCodeAt(i % k.length));
     return btoa(String.fromCharCode(...s));
   }
   xorCifrar("seuUsuario:suaSenha", "TrueExpert2026#");
   ```

2. Copie o resultado para `TOKEN_ARDUINO` no `.ino`, apague o comentário com a senha ao lado e carregue de novo.

Use letras sem acento, números e símbolos comuns, com até 30 caracteres somando usuário e senha. Não publique o arquivo com o seu token.

### Memória

| Placa | Flash usada | RAM estática |
| --- | --- | --- |
| Uno | 31.392 de 32.256 bytes (97%) | 775 de 2.048 bytes |
| Uno, com `DEBUG_SERIAL 0` | 29.346 de 32.256 bytes (91%) | 600 de 2.048 bytes |
| Mega | 32.320 de 253.952 bytes (13%) | 811 de 8.192 bytes |

Medido com avr-gcc 7.3 e a biblioteca Ethernet 2.0.2. Se faltar espaço no Uno, mude `DEBUG_SERIAL` para `0`.

## Como funciona

```mermaid
flowchart LR
    N["Navegador"] <-- "HTTP com token" --> A["Arduino + W5100"]
    T["NTP.br"] -- "hora" --> A
    A <-- "agenda" --> E[("EEPROM")]
    A -- "D8" --> Q["Relé Quarto"]
    A -- "D9" --> G["Relé Garagem"]
```

- Ao ligar, o Arduino carrega a agenda da EEPROM e busca a hora por NTP. Se estiver dentro de um período agendado, liga o relé.
- O estado ligado manualmente **não** é salvo: depois de uma queda de energia, os relés voltam desligados.
- Alterar ou desativar uma agenda não muda o relé na hora. Ela só age nos horários marcados.

### API HTTP

Todas as rotas usam `GET` e, exceto a página e o login, exigem `&k=<token>` no fim.

| Rota | O que faz |
| --- | --- |
| `/` | Entrega a página |
| `/?auth=<token>` | Confere o login (`200` ou `401`) |
| `/?status` | Estado dos relés, hora e agendas |
| `/?l2`, `/?d2` | Liga ou desliga o Quarto |
| `/?l3`, `/?d3` | Liga ou desliga a Garagem |
| `/?s2=1-1830-2300` | Agenda o Quarto: ativa, liga 18:30, desliga 23:00 |
| `/?s3=0-1800-2300` | O mesmo para a Garagem (aqui, desativada) |
| `/?ts=<epoch>` | Acerta a hora, se o NTP ainda não tiver acertado |

Exemplo de resposta do `/?status`:

```text
E2:1,E3:0;T=19:24:07;F=2;A2=1-1830-2300;A3=0-1800-2300
```

`E` é o estado de cada relé, `T` a hora, `F` a origem dela (0 nenhuma, 1 navegador, 2 NTP) e `A` a agenda.

## Segurança

> [!CAUTION]
> Não abra a porta deste projeto para a internet. Para acessar de fora de casa, use uma VPN no roteador (WireGuard, por exemplo).

- A conexão é HTTP, sem criptografia. O XOR do login apenas disfarça a senha: quem capturar o tráfego consegue recuperá-la.
- O token é fixo e não há bloqueio por tentativas erradas.
- As versões 2.1 e 3 aceitam comandos **sem login**. Use a 4.

## Versões

| Versão | Arquivo | Destaques |
| --- | --- | --- |
| **4.0** (atual) | `TrueExpert_RemoteAutomation_V4.ino` | Agendamento, hora por NTP, token em todos os comandos |
| 3.0 | `TrueExpert_RemoteAutomation_V3.ino` | Interface nova embutida no Arduino, login, tema escuro |
| 2.1 (legado) | `RoboCore_Remote_AutomationV2_1.ino` | Base original, com CSS, JS e imagens hospedados à parte |

## Contribuindo

Encontrou um problema ou tem uma ideia? Abra uma [issue](https://github.com/IgorIsaiasBanlian/eumandonacasa/issues). Para enviar código, faça um fork, crie uma branch e abra um pull request dizendo em qual placa você testou.

## Licença

Copyright © 2026 Igor Isaias Banlian.

Distribuído exclusivamente sob a **GNU General Public License, versão 3** (`GPL-3.0-only`). Você pode usar, estudar, modificar e redistribuir, desde que mantenha a mesma licença e ofereça o código-fonte. Não há garantia de nenhum tipo. O texto completo está em [LICENSE](LICENSE).

**Exceção:** os arquivos da versão 2.1 (`RoboCore_Remote_AutomationV2_1.ino`, `RemoteAutomationV2.0.css`, `RemoteAutomationV2.0.js`, `PoweredBy_RoboCore_small.png`, `modulo_rele.png` e `modulo_rele_on.png`) vêm do projeto de exemplo da [RoboCore](https://www.robocore.net) ou derivam dele. Os direitos são dos respectivos autores, e a GPL acima não se aplica a eles.
