# Manual do Usuário — Controlador MIDI Blackbox (ESP32-S3)

Este manual descreve a operação, navegação e estrutura do firmware do controlador MIDI baseado em **ESP32-S3**, desenvolvido sob medida para controle de pedaleiras (especialmente a **M-VAVE Blackbox** com firmwares V21+). O sistema suporta operação nos modos **USB Host** e **USB Device** (com salvamento automático da última seleção na memória NVS), contando com display OLED SSD1306, 10 botões físicos de acionamento MIDI e 4 botões dedicados de navegação/edição.

---

## 1. Visão Geral do Hardware e Modos de Inicialização

O controlador possui dois modos de operação USB. O sistema **salva automaticamente** a última configuração utilizada na memória interna (NVS). Caso deseje alternar o modo, basta manter pressionado o botão correspondente no momento em que ligar o controlador:

* **Modo Device:** Mantenha o **Botão 1 (GPIO 6)** pressionado ao ligar o controlador (salva como padrão para os próximos boots).
* **Modo Host (Padrão para a Blackbox):** Mantenha o **Botão 6 (GPIO 17)** pressionado ao ligar o controlador (salva como padrão para os próximos boots).
* **Boot Normal:** Se nenhum desses botões for pressionado ao ligar, o controlador inicia no último modo salvo na memória.

---

## 2. Estrutura de Presets e Páginas

O sistema opera com **80 presets totais**, organizados em duas camadas lógicas:
1. **Páginas de Presets (Páginas 0 a 7):** Cada página contém 10 botões virtuais, totalizando os 80 presets do sistema (`01` a `80`).
2. **Páginas de Effect Change (Páginas 8 a 87):** Cada um dos 80 presets possui uma **página de efeitos dedicada** para controle individual de blocos (FX, AMP, MOD, Delay, Reverb), controles de Tap Tempo e navegação sequencial de presets.

---

## 3. Navegação, Pressionamento Longo (>500ms) e Modo Momentâneo

Cada botão possui três slots configuráveis de comando: **`PRESS`**, **`RELEASE`** e **`LONG PRESS`**. O comportamento do botão depende do que está configurado no slot **`LONG PRESS`**:

* **`OFF` (`00 00 00 00`) — Modo Momentâneo:** Desativa o pressionamento longo naquele botão. O comando de **`PRESS`** é enviado **imediatamente ao pressionar** (borda de descida, sem esperar 500ms) e o comando de **`RELEASE`** é enviado **ao soltar** (borda de subida), ideal para *sustain*, *tap tempo* e efeitos momentâneos.
* **`DEF` (`FF 00 00 00`) — Comportamento Interno Padrão:** Mantém as funções internas de fábrica listadas na tabela abaixo (o toque curto envia `PRESS` + `RELEASE` ao soltar; o toque longo acima de 500ms executa a função interna).
* **Comando MIDI Customizado (`PC` / `CC` / `RAW`):** O toque curto envia `PRESS` + `RELEASE` ao soltar; o toque longo acima de 500ms envia o comando MIDI configurado no slot `LONG PRESS`.

### Comportamento Padrão de Fábrica (`DEF` vs `OFF`)
* **Páginas de Presets (0 a 7):** Todos os 10 botões iniciam em **`DEF`** (permitindo troca direta de páginas, afinador no botão 5 e entrada no *Effect Change* no botão 10).
* **Páginas de Effect Change (8 a 87):** Apenas o botão **10** (sair para a página de presets) iniciam em **`DEF`**. Os demais botões (`1–9`) iniciam em **`OFF`** (modo momentâneo imediato).

### Tabela de Funções Internas Padrão para Long Press (`DEF` >500ms)

| Botão Físico | Ação de Pressionamento Longo (>500ms) |
| :--- | :--- |
| **Botão 1** | Vai direto para a **Página de Presets 0** (Presets 01–10) |
| **Botão 2** | Vai direto para a **Página de Presets 1** (Presets 11–20) |
| **Botão 3** | Vai direto para a **Página de Presets 2** (Presets 21–30) |
| **Botão 4** | Vai direto para a **Página de Presets 3** (Presets 31–40) |
| **Botão 5** | **Afinador (Tuner — Alternância Ligar/Desligar):** Funciona globalmente em qualquer página quando em `DEF`. O 1º toque longo envia `CC 28` com valor `127` (`{0x0B, 0xB0, 0x1C, 0x7F}`) para ativar o afinador; o 2º toque longo envia `CC 28` com valor `0` (`{0x0B, 0xB0, 0x1C, 0x00}`) para sair do afinador. |
| **Botão 6** | Vai direto para a **Página de Presets 4** (Presets 41–50) |
| **Botão 7** | Vai direto para a **Página de Presets 5** (Presets 51–60) |
| **Botão 8** | Vai direto para a **Página de Presets 6** (Presets 61–70) |
| **Botão 9** | Vai direto para a **Página de Presets 7** (Presets 71–80) |
| **Botão 10** | **Ação Contextual:**<br>• **Nas Páginas de Presets (0–7):** Entra na página de *Effect Change* do preset atualmente selecionado.<br>• **Nas Páginas de Effect Change (8–87):** Sai da tela de efeitos e retorna à página de presets de origem, mantendo o cursor sobre o preset exato. |

---

## 4. Páginas de Effect Change (Efeitos por Preset)

Ao acionar o Botão 10 por mais de 500ms em cima de um preset, o display exibe o identificador do preset (ex: `Ef:01` a `Ef:80`) e os toques curtos nos botões físicos assumem funções dedicadas ao controle de blocos de efeito, Tap Tempo e troca rápida de presets:

| Botão Físico | Função na Página de Efeitos (Toque Curto) | Comando MIDI Padrão (Hex / Decimal) |
| :--- | :--- | :--- |
| **Botão 1** | **FX** (Efeitos de drive/filtro/compressor) | `{0x0B, 0xB0, 0x00, 0x00}` (CC 0, Val 0) |
| **Botão 2** | **MOD** (Modulação) | `{0x0B, 0xB0, 0x02, 0x00}` (CC 2, Val 0) |
| **Botão 3** | **DLY** (Delay) | `{0x0B, 0xB0, 0x03, 0x00}` (CC 3, Val 0) |
| **Botão 4** | **TAP TEMPO MOD:** Define o andamento da modulação por batidas. | `{0x0B, 0xB0, 0x28, 0x7F}` (CC 40, Val 127) |
| **Botão 5** | **TAP TEMPO DLY:** Define o andamento do delay por batidas. | `{0x0B, 0xB0, 0x29, 0x7F}` (CC 41, Val 127) |
| **Botão 6** | **REV** (Reverb) | `{0x0B, 0xB0, 0x04, 0x00}` (CC 4, Val 0) |
| **Botão 7** | **AMP** (Amplificador) | `{0x0B, 0xB0, 0x01, 0x00}` (CC 1, Val 0) |
| **Botão 8** | **CAB** (Cabinet / IR) | `{0x0B, 0xB0, 0x05, 0x00}` (CC 5, Val 0) |
| **Botão 9** | **Preset Anterior:** Desce para a página de efeitos do preset imediatamente anterior e envia o comando MIDI do novo preset para a pedaleira. | *Navegação + MIDI* |
| **Botão 10** | **Preset Posterior:** Sobe para a página de efeitos do preset imediatamente posterior e envia o comando MIDI do novo preset para a pedaleira. | *Navegação + MIDI* |

---

## 5. Modo de Edição de Comandos MIDI

Os comandos de cada página são armazenados na memória NVS em **blocos compactados por página (blobs)** (`pg_0` a `pg_87`), contendo os dados de `PRESS`, `RELEASE` e `LONG PRESS` de todos os 10 botões daquela página.

Para alterar qualquer comando:

1. Selecione o botão desejado usando os botões **`UP` / `DOWN`** ou pressionando rapidamente o botão físico correspondente.
2. Pressione **`*` (Star)** para abrir o **submenu de edição**, que exibe 4 opções:
   * **`PRESS`** — Edição amigável (4 linhas) do comando enviado ao pressionar.
   * **`RELEASE`** — Edição amigável (4 linhas) do comando enviado ao soltar.
   * **`LONG PRESS`** — Edição amigável (4 linhas) do comando ou comportamento no pressionamento longo.
   * **`RAW`** — Edição hexadecimal direta dos 3 pacotes (`P`, `R`, `L`).
3. No submenu, use **`UP` / `DOWN`** para escolher a opção, **`*`** para entrar ou **`#` (Hash)** para voltar ao modo normal (sem necessidade de salvar).

### 5.1. Edição Amigável de 4 Linhas (`PRESS`, `RELEASE`, `LONG PRESS`)
* **`TIPO`:** Alterna entre `OFF`, `PC` (Program Change), `CC` (Control Change) e — exclusivamente em `LONG PRESS` — `DEF` (comportamento interno padrão).
* **`CH`:** Canal MIDI (`01` a `16`).
* **`NUM`:** Número do programa (`PC`) ou controlador (`CC`) (`000` a `127`).
* **`VAL`:** Valor do controlador (`CC`) (`000` a `127`).

**Controles:**
* **`UP` / `DOWN`:** Altera o valor do campo selecionado.
* **`*` (Star):** Avança para a próxima linha (`TIPO` → `CH` → `NUM` → `VAL`).
* **`#` (Hash — toque curto):** **Salva** as alterações da página na NVS e retorna ao modo normal.
* **`HOLD #` (>1s):** **Cancela** a edição e retorna ao modo normal sem salvar.

### 5.2. Edição Hexadecimal (`RAW`)
Permite editar diretamente os 4 bytes (USB-MIDI) das linhas **`P`** (`PRESS`), **`R`** (`RELEASE`) e **`L`** (`LONG PRESS`):
* **`UP` / `DOWN`:** Altera o valor do nibble (hexadecimal) selecionado.
* **`*` (Star — toque curto):** Avança entre os nibbles e bytes do comando atual.
* **`HOLD *` (>1s):** Alterna entre as linhas `P` → `R` → `L`.
* **`#` (Hash — toque curto):** **Salva** as alterações da página na NVS e retorna ao modo normal.
* **`HOLD #` (>1s):** **Cancela** a edição sem salvar.

---

## 6. Display e Indicadores Visuais

* **Linha Superior (Modo Normal):** Exibe a porcentagem da bateria (`Bat:XXX%`) e a localização atual (`Pg:X/7` para páginas de preset de 0 a 7, ou `Ef:01` a `Ef:80` para as páginas de efeitos). Presets de 1 a 9 utilizam zero à esquerda (`Ef:01` a `Ef:09`) para evitar confusão visual com as páginas de preset.
* **Rodapé (Modo Normal):** Exibe `*Edit` à esquerda e o modo USB atual à direita: **`HST`** (USB Host) ou **`DEV`** (USB Device).
* **Modo Standby (Economia de Energia):** Após inatividade, o display entra em modo de economia exibindo o número do preset (`01` a `80`) ou da página atual (`0` a `7`) em tamanho ampliado.