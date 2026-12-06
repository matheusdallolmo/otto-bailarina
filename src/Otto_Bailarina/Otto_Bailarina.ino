/*
 * Otto_Bailarina.ino
 * Projeto: Otto-Bailarina (ESP32 + 6 Servos SG-90 + RemoteXY Wi-Fi)
 *
 * Funcionalidades:
 *   - Inicia na posição IDLE (braços levemente para baixo, pernas e pés em 90°)
 *   - Switch "danca": liga/desliga o modo de dança (máx. 2 motores por vez)
 *   - Botão "tchau_esquerdo": acena com o braço esquerdo e volta para IDLE
 *   - Botão "tchau_direito": acena com o braço direito e volta para IDLE
 *   - Joystick: anda nas 4 direções (Frente, Trás, Esquerda, Direita) de forma
 *     suave e por etapas (máx. 2 motores por vez), voltando para IDLE ao soltar
 *
 * Mapeamento dos motores:
 *   [0] Braço direito  (D27): 180 = Cima | 90 = T-Pose |  45 = Idle |   0 = Baixo
 *   [1] Braço esquerdo (D13):   0 = Cima | 90 = T-Pose | 135 = Idle | 180 = Baixo
 *   [2] Pé direito     (D14):   0 = Dentro | 90 = Idle | 180 = Fora  (limite: 60..120)
 *   [3] Pé esquerdo    (D25):   0 = Dentro | 90 = Idle | 180 = Fora  (limite: 60..120)
 *   [4] Perna direita  (D12):   0 = Dentro | 90 = Idle | 180 = Fora  (limite: 60..120)
 *   [5] Perna esquerda (D26): 180 = Fora   | 90 = Idle |   0 = Dentro (limite: 60..120)
 */

//////////////////////////////////////////////
//        RemoteXY include library          //
//////////////////////////////////////////////

// you can enable debug logging to Serial at 115200
//#define REMOTEXY__DEBUGLOG

// RemoteXY select connection mode and include library
#define REMOTEXY_MODE__ESP32CORE_WIFI_POINT

#include <WiFi.h>

// RemoteXY connection settings
#define REMOTEXY_WIFI_SSID "Otto-Bailarina"
#define REMOTEXY_WIFI_PASSWORD ""
#define REMOTEXY_SERVER_PORT 6377

#include <RemoteXY.h>

// RemoteXY GUI configuration (84 bytes V19 - Horizontal 200x106 com labels, 4 elementos)
#pragma pack(push, 1)
uint8_t const PROGMEM RemoteXY_CONF_PROGMEM[] =   // 84 bytes V19 (Horizontal 200x106)
  { 255,5,0,0,0,77,0,19,0,0,0,0,31,1,200,106,1,1,4,0,
  2,95,64,45,24,1,2,26,31,31,'D','A','N','C','A','1',0,'P','A','R','A','R',0,
  1,95,22,45,24,0,2,31,'T','C','H','A','U',' ','E',0,
  1,148,22,45,24,0,2,31,'T','C','H','A','U',' ','D',0,
  5,15,23,60,60,0,2,26,31 };
struct {
    // input variables
  uint8_t danca_01;       // =1 if switch ON and =0 if OFF
  uint8_t tchau_esquerdo; // =1 if button pressed, else =0
  uint8_t tchau_direito;  // =1 if button pressed, else =0
  int8_t  joystick_01_x;  // from -100 to 100
  int8_t  joystick_01_y;  // from -100 to 100
    // other variable
  uint8_t connect_flag;   // =1 if wire connected, else =0
} RemoteXY;
#pragma pack(pop)

/////////////////////////////////////////////
//           END RemoteXY include          //
/////////////////////////////////////////////

// ============================================================================
// CONFIGURAÇÃO DOS MOTORES E PWM (LEDC NATIVO ESP32)
// ============================================================================
const int QTD_MOTORES = 6;

struct MotorOtto {
  const char* nome;
  int pino;
  int anguloMinSeguranca;
  int anguloMaxSeguranca;
};

const MotorOtto MOTORES[QTD_MOTORES] = {
  { "Braco Direito",  27,  0, 180 },
  { "Braco Esquerdo", 13,  0, 180 },
  { "Pe Direito",     14, 60, 120 }, // Máximo +-30 graus em relação a 90
  { "Pe Esquerdo",    25, 60, 120 }, // Máximo +-30 graus em relação a 90
  { "Perna Direita",  12, 60, 120 }, // Máximo +-30 graus em relação a 90
  { "Perna Esquerda", 26, 60, 120 }  // Máximo +-30 graus em relação a 90
};

// Posição IDLE: braços levemente para baixo (45° direito / 135° esquerdo), pernas e pés em 90°
const int POS_IDLE[QTD_MOTORES] = { 45, 135, 90, 90, 90, 90 };

const int PWM_FREQ_HZ   = 50;
const int PWM_RESOLUCAO = 14;
const int PWM_MAX_DUTY  = (1 << PWM_RESOLUCAO) - 1;
const int PULSO_MIN_US  = 500;
const int PULSO_MAX_US  = 2400;

// Zona morta do joystick (-25 a +25) para evitar tremores quando solto
const int JOYSTICK_ZONA_MORTA = 25;

// ============================================================================
// COREOGRAFIAS E MARCHA (NÃO-BLOQUEANTES, MÁXIMO 2 MOTORES POR PASSO)
// ============================================================================
struct PassoMovimento {
  int angulos[QTD_MOTORES]; // { BracoDir, BracoEsq, PeDir, PeEsq, PernaDir, PernaEsq }
  unsigned long duracaoMs;
  unsigned long pausaMs;
};

// --- Dança (pés sempre simétricos para manter os dois apoios no chão sem desequilibrar) ---
const PassoMovimento COREOGRAFIA_DANCA[] = {
  { {  20,  30,  90,  90,  90,  90 }, 450,  80 }, // 1. Braços abaixam
  { {  20,  30, 108, 108,  90,  90 }, 350,  80 }, // 2. Pés abrem simétricos (pontinha leve)
  { {  20,  30, 108, 108, 108, 108 }, 350, 120 }, // 3. Pernas giram juntas para um lado
  { { 150, 160, 108, 108, 108, 108 }, 450,  80 }, // 4. Braços sobem
  { { 150, 160,  90,  90, 108, 108 }, 350,  80 }, // 5. Pés apoiam retos no chão
  { { 150, 160,  90,  90,  72,  72 }, 350, 120 }, // 6. Pernas giram juntas para o outro lado
  { { 175,   5,  90,  90,  72,  72 }, 500,  80 }, // 7. Pose Bailarina (braços no alto)
  { { 175,   5, 110, 110,  72,  72 }, 350,  80 }, // 8. Pés abrem simétricos na pose final
  { { 175,   5, 110, 110,  90,  90 }, 350, 250 }, // 9. Pernas alinham para frente
  { {  45, 135, 110, 110,  90,  90 }, 450,  80 }, // 10. Braços voltam para IDLE
  { {  45, 135,  90,  90,  90,  90 }, 350, 300 }  // 11. Pés voltam para IDLE
};
const int QTD_PASSOS_DANCA = sizeof(COREOGRAFIA_DANCA) / sizeof(COREOGRAFIA_DANCA[0]);

// --- Tchau Direito (D27) ---
const PassoMovimento COREOGRAFIA_TCHAU_DIR[] = {
  { { 160, 135,  90,  90,  90,  90 }, 400,  40 },
  { { 115, 135,  90,  90,  90,  90 }, 250,  30 },
  { { 160, 135,  90,  90,  90,  90 }, 250,  30 },
  { { 115, 135,  90,  90,  90,  90 }, 250,  30 },
  { { 160, 135,  90,  90,  90,  90 }, 250,  80 },
  { {  45, 135,  90,  90,  90,  90 }, 450,   0 }
};

// --- Tchau Esquerdo (D13) ---
const PassoMovimento COREOGRAFIA_TCHAU_ESQ[] = {
  { {  45,  20,  90,  90,  90,  90 }, 400,  40 },
  { {  45,  65,  90,  90,  90,  90 }, 250,  30 },
  { {  45,  20,  90,  90,  90,  90 }, 250,  30 },
  { {  45,  65,  90,  90,  90,  90 }, 250,  30 },
  { {  45,  20,  90,  90,  90,  90 }, 250,  80 },
  { {  45, 135,  90,  90,  90,  90 }, 450,   0 }
};
const int QTD_PASSOS_TCHAU = 6;

// --- Caminhada nas 4 direções (apenas 2 motores por fase: pés -> pernas -> pés -> pernas) ---
enum DirecaoAndar {
  DIR_PARADO = 0,
  DIR_FRENTE,
  DIR_TRAS,
  DIR_ESQUERDA,
  DIR_DIREITA
};

const PassoMovimento MARCHA_FRENTE[4] = {
  { { 45, 135, 108,  72,  90,  90 }, 310, 35 }, // 1. Inclina suavemente nos pés
  { { 45, 135, 108,  72,  72, 108 }, 310, 35 }, // 2. Gira pernas para frente
  { { 45, 135,  72, 108,  72, 108 }, 310, 35 }, // 3. Troca apoio nos pés
  { { 45, 135,  72, 108, 108,  72 }, 310, 35 }  // 4. Completa passo nas pernas
};

const PassoMovimento MARCHA_TRAS[4] = {
  { { 45, 135, 108,  72,  90,  90 }, 310, 35 }, // 1. Inclina suavemente nos pés
  { { 45, 135, 108,  72, 108,  72 }, 310, 35 }, // 2. Gira pernas para trás
  { { 45, 135,  72, 108, 108,  72 }, 310, 35 }, // 3. Troca apoio nos pés
  { { 45, 135,  72, 108,  72, 108 }, 310, 35 }  // 4. Completa passo nas pernas
};

const PassoMovimento MARCHA_ESQUERDA[4] = {
  { { 45, 135,  72, 108,  90,  90 }, 310, 35 }, // 1. Inclina suavemente nos pés
  { { 45, 135,  72, 108, 108, 108 }, 310, 35 }, // 2. Gira corpo à esquerda (sentido oposto ao direita)
  { { 45, 135, 108,  72, 108, 108 }, 310, 35 }, // 3. Troca apoio nos pés
  { { 45, 135, 108,  72,  90,  90 }, 310, 35 }  // 4. Retorna pernas
};

const PassoMovimento MARCHA_DIREITA[4] = {
  { { 45, 135,  72, 108,  90,  90 }, 310, 35 }, // 1. Inclina suavemente nos pés
  { { 45, 135,  72, 108,  72,  72 }, 310, 35 }, // 2. Gira corpo à direita
  { { 45, 135, 108,  72,  72,  72 }, 310, 35 }, // 3. Troca apoio nos pés
  { { 45, 135, 108,  72,  90,  90 }, 310, 35 }  // 4. Retorna pernas
};

// ============================================================================
// ESTADO DO CONTROLE DE MOVIMENTO
// ============================================================================
int posAtual[QTD_MOTORES]       = { 45, 135, 90, 90, 90, 90 };
int posInicioPasso[QTD_MOTORES] = { 45, 135, 90, 90, 90, 90 };
int posAlvo[QTD_MOTORES]        = { 45, 135, 90, 90, 90, 90 };

bool dancaAtivaAnterior = false;
bool tchauDirAnterior   = false;
bool tchauEsqAnterior   = false;

int  tchauAtivoLado     = 0; // 0 = nenhum, 1 = direito, 2 = esquerdo
int  passoTchau         = 0;
int  passoDanca         = 0;
int  passoAndar         = 0;

DirecaoAndar direcaoAtual    = DIR_PARADO;
DirecaoAndar direcaoAnterior = DIR_PARADO;

bool emMovimento        = false;
bool emPausa            = false;
int  etapaRetornoIdle   = 0; // 0 = inativo, 1 = braços, 2 = pés, 3 = pernas

unsigned long inicioPassoMs  = 0;
unsigned long inicioPausaMs  = 0;
unsigned long duracaoAtualMs = 300;
unsigned long pausaAtualMs   = 0;
unsigned long ultimoUpdateMs = 0;

int anguloParaDuty(int angulo) {
  angulo = constrain(angulo, 0, 180);
  long pulsoUs = map(angulo, 0, 180, PULSO_MIN_US, PULSO_MAX_US);
  return (int)((pulsoUs * PWM_MAX_DUTY) / 20000L);
}

void escreverMotor(int indice, int angulo) {
  angulo = constrain(angulo, MOTORES[indice].anguloMinSeguranca, MOTORES[indice].anguloMaxSeguranca);
  int duty = anguloParaDuty(angulo);

#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(MOTORES[indice].pino, duty);
#else
  ledcWrite(indice, duty);
#endif
}

void iniciarTransicaoSegura(const int novosAlvos[QTD_MOTORES], unsigned long duracaoMs, unsigned long pausaMs) {
  for (int i = 0; i < QTD_MOTORES; i++) {
    posInicioPasso[i] = posAtual[i];
    posAlvo[i] = constrain(novosAlvos[i], MOTORES[i].anguloMinSeguranca, MOTORES[i].anguloMaxSeguranca);
  }
  duracaoAtualMs = max(1UL, duracaoMs);
  pausaAtualMs   = pausaMs;
  inicioPassoMs  = millis();
  emMovimento    = true;
  emPausa        = false;
}

void avancarRetornoIdle() {
  while (etapaRetornoIdle >= 1 && etapaRetornoIdle <= 3) {
    int i0 = (etapaRetornoIdle - 1) * 2;
    int i1 = i0 + 1;

    // Pula o grupo se os 2 motores dele já estiverem na posição IDLE
    if (posAtual[i0] == POS_IDLE[i0] && posAtual[i1] == POS_IDLE[i1]) {
      etapaRetornoIdle++;
      continue;
    }

    int alvos[QTD_MOTORES];
    for (int i = 0; i < QTD_MOTORES; i++) {
      alvos[i] = posAtual[i];
    }
    alvos[i0] = POS_IDLE[i0];
    alvos[i1] = POS_IDLE[i1];

    etapaRetornoIdle++;
    if (etapaRetornoIdle > 3) {
      etapaRetornoIdle = 0;
    }
    iniciarTransicaoSegura(alvos, 280, 40);
    return;
  }
  etapaRetornoIdle = 0;
}

DirecaoAndar lerDirecaoJoystick() {
  int x = RemoteXY.joystick_01_x;
  int y = RemoteXY.joystick_01_y;

  if (abs(x) <= JOYSTICK_ZONA_MORTA && abs(y) <= JOYSTICK_ZONA_MORTA) {
    return DIR_PARADO;
  }

  // Prioriza o eixo com maior inclinação do joystick
  if (abs(y) >= abs(x)) {
    return (y > 0) ? DIR_FRENTE : DIR_TRAS;
  } else {
    return (x > 0) ? DIR_DIREITA : DIR_ESQUERDA;
  }
}

void atualizarServos(bool dancaAtiva) {
  unsigned long agora = millis();

  if (agora - ultimoUpdateMs < 20) {
    return;
  }
  ultimoUpdateMs = agora;

  if (emMovimento) {
    unsigned long decorrido = agora - inicioPassoMs;
    float progresso = (float)decorrido / (float)duracaoAtualMs;

    if (progresso >= 1.0f) {
      for (int i = 0; i < QTD_MOTORES; i++) {
        if (posAlvo[i] != posInicioPasso[i]) {
          posAtual[i] = posAlvo[i];
          escreverMotor(i, posAtual[i]);
        }
      }
      emMovimento = false;
      if (pausaAtualMs > 0) {
        emPausa = true;
        inicioPausaMs = agora;
      }
    } else {
      float suave = progresso * progresso * (3.0f - 2.0f * progresso);
      for (int i = 0; i < QTD_MOTORES; i++) {
        if (posAlvo[i] != posInicioPasso[i]) {
          int angulo = posInicioPasso[i] + (int)round((posAlvo[i] - posInicioPasso[i]) * suave);
          posAtual[i] = angulo;
          escreverMotor(i, angulo);
        }
      }
    }
    return;
  }

  if (emPausa) {
    if (agora - inicioPausaMs >= pausaAtualMs) {
      emPausa = false;
    } else {
      return;
    }
  }

  if (dancaAtiva) {
    iniciarTransicaoSegura(
      COREOGRAFIA_DANCA[passoDanca].angulos,
      COREOGRAFIA_DANCA[passoDanca].duracaoMs,
      COREOGRAFIA_DANCA[passoDanca].pausaMs
    );
    passoDanca = (passoDanca + 1) % QTD_PASSOS_DANCA;
  } else if (tchauAtivoLado != 0) {
    if (passoTchau < QTD_PASSOS_TCHAU) {
      const PassoMovimento* seq = (tchauAtivoLado == 1) ? COREOGRAFIA_TCHAU_ESQ : COREOGRAFIA_TCHAU_DIR;
      iniciarTransicaoSegura(seq[passoTchau].angulos, seq[passoTchau].duracaoMs, seq[passoTchau].pausaMs);
      passoTchau++;
    } else {
      tchauAtivoLado = 0;
      Serial.println("Tchau finalizado -> Posicao IDLE");
    }
  } else if (direcaoAtual != DIR_PARADO) {
    const PassoMovimento* marcha = MARCHA_FRENTE;
    if (direcaoAtual == DIR_TRAS)     marcha = MARCHA_TRAS;
    if (direcaoAtual == DIR_ESQUERDA) marcha = MARCHA_ESQUERDA;
    if (direcaoAtual == DIR_DIREITA)  marcha = MARCHA_DIREITA;

    iniciarTransicaoSegura(
      marcha[passoAndar].angulos,
      marcha[passoAndar].duracaoMs,
      marcha[passoAndar].pausaMs
    );
    passoAndar = (passoAndar + 1) % 4;
  } else if (etapaRetornoIdle > 0) {
    avancarRetornoIdle();
  }
}

void setup() {
  Serial.begin(115200);
  RemoteXY_Init();

  WiFi.setTxPower(WIFI_POWER_11dBm);
  delay(200);

  // Liga os servos um por um na posição IDLE
  for (int i = 0; i < QTD_MOTORES; i++) {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcAttach(MOTORES[i].pino, PWM_FREQ_HZ, PWM_RESOLUCAO);
#else
    ledcSetup(i, PWM_FREQ_HZ, PWM_RESOLUCAO);
    ledcAttachPin(MOTORES[i].pino, i);
#endif
    posAtual[i] = POS_IDLE[i];
    escreverMotor(i, POS_IDLE[i]);
    delay(150);
  }

  Serial.println("Otto Bailarina pronto em IDLE! Conecte no Wi-Fi 'Otto-Bailarina' e abra o app RemoteXY.");
}

void loop() {
  RemoteXYEngine.handler();

  bool dancaAtiva = (RemoteXY.danca_01 == 1);
  bool tchauDirPress = (RemoteXY.tchau_direito == 1);
  bool tchauEsqPress = (RemoteXY.tchau_esquerdo == 1);

  // 1. Switch de dança
  if (dancaAtiva != dancaAtivaAnterior) {
    dancaAtivaAnterior = dancaAtiva;

    if (dancaAtiva) {
      Serial.println("Modo danca ATIVADO");
      tchauAtivoLado = 0;
      direcaoAtual = DIR_PARADO;
      etapaRetornoIdle = 0;
      passoDanca = 0;
      emMovimento = false;
      emPausa = false;
    } else {
      Serial.println("Modo danca DESATIVADO -> Voltando para IDLE por grupos");
      emMovimento = false;
      emPausa = false;
      etapaRetornoIdle = 1;
      avancarRetornoIdle();
    }
  }

  // 2. Botões de tchau (quando não está dançando nem acenando)
  if (!dancaAtiva && tchauAtivoLado == 0) {
    if (tchauDirPress && !tchauDirAnterior) {
      Serial.println("Tchau DIREITO!");
      direcaoAtual = DIR_PARADO;
      etapaRetornoIdle = 0;
      passoTchau = 0;
      emMovimento = false;
      emPausa = false;
      tchauAtivoLado = 1;
    } else if (tchauEsqPress && !tchauEsqAnterior) {
      Serial.println("Tchau ESQUERDO!");
      direcaoAtual = DIR_PARADO;
      etapaRetornoIdle = 0;
      passoTchau = 0;
      emMovimento = false;
      emPausa = false;
      tchauAtivoLado = 2;
    }
  }
  tchauDirAnterior = tchauDirPress;
  tchauEsqAnterior = tchauEsqPress;

  // 3. Joystick de caminhada (quando não está dançando nem acenando)
  if (!dancaAtiva && tchauAtivoLado == 0) {
    direcaoAtual = lerDirecaoJoystick();
    if (direcaoAtual != direcaoAnterior) {
      if (direcaoAtual == DIR_PARADO) {
        Serial.println("Joystick solto -> Voltando para IDLE");
        etapaRetornoIdle = 1;
      } else {
        Serial.print("Andando direcao: ");
        Serial.println((int)direcaoAtual);
        etapaRetornoIdle = 0;
        passoAndar = 0;
      }
      direcaoAnterior = direcaoAtual;
    }
  }

  atualizarServos(dancaAtiva);
}
