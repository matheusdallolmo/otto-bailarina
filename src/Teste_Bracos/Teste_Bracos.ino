/*
 * Teste_Bracos.ino
 * Projeto: Otto-Bailarina (ESP32 + Servos SG-90)
 *
 * Objetivo:
 *   Testar os dois motores dos braços juntos em loop contínuo (movimento espelhado):
 *   - Braço direito:  Inicial = 0   | Máximo = 180
 *   - Braço esquerdo: Inicial = 180 | Máximo = 0
 *
 * Não requer bibliotecas externas: usa o PWM nativo (LEDC) do ESP32,
 * compatível tanto com o pacote ESP32 v2.x quanto v3.x na Arduino IDE.
 */

// ============================================================================
// CONFIGURAÇÃO DOS PINOS E ÂNGULOS DOS BRAÇOS
// ============================================================================
// Ajuste os pinos GPIO conforme a ligação física no seu ESP32:
const int PINO_BRACO_DIREITO  = 27; // D27
const int PINO_BRACO_ESQUERDO = 13; // D13

const int DIREITO_INICIAL  = 0;
const int DIREITO_MAXIMO   = 180;

const int ESQUERDO_INICIAL = 180;
const int ESQUERDO_MAXIMO  = 0;

const int ATRASO_MOVIMENTO_MS = 1000; // 1 segundo entre cada movimento

// Configuração do sinal PWM para o micro servo SG-90
const int PWM_FREQ_HZ = 50;       // 50 Hz (período de 20.000 us)
const int PWM_RESOLUCAO = 14;     // 14 bits (compatível com todos os modelos de ESP32)
const int PWM_MAX_DUTY = (1 << PWM_RESOLUCAO) - 1;
const int PULSO_MIN_US = 500;     // 0 grau
const int PULSO_MAX_US = 2400;    // 180 graus

// Canais PWM (usados no pacote ESP32 v2.x)
const int CANAL_DIREITO  = 0;
const int CANAL_ESQUERDO = 1;

int anguloParaDuty(int angulo) {
  angulo = constrain(angulo, 0, 180);
  long pulsoUs = map(angulo, 0, 180, PULSO_MIN_US, PULSO_MAX_US);
  return (int)((pulsoUs * PWM_MAX_DUTY) / 20000L);
}

void moverBraco(int pino, int canal, const char* nome, int angulo) {
  angulo = constrain(angulo, 0, 180);
  int duty = anguloParaDuty(angulo);

#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(pino, duty);
#else
  ledcWrite(canal, duty);
#endif

  Serial.print(nome);
  Serial.print(" [GPIO ");
  Serial.print(pino);
  Serial.print("] -> ");
  Serial.print(angulo);
  Serial.println(" graus");
}

void setup() {
  Serial.begin(115200);
  delay(300);

  Serial.println();
  Serial.println("=== Teste dos Braços (ESP32 + SG-90) ===");

#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(PINO_BRACO_DIREITO, PWM_FREQ_HZ, PWM_RESOLUCAO);
  ledcAttach(PINO_BRACO_ESQUERDO, PWM_FREQ_HZ, PWM_RESOLUCAO);
#else
  ledcSetup(CANAL_DIREITO, PWM_FREQ_HZ, PWM_RESOLUCAO);
  ledcAttachPin(PINO_BRACO_DIREITO, CANAL_DIREITO);

  ledcSetup(CANAL_ESQUERDO, PWM_FREQ_HZ, PWM_RESOLUCAO);
  ledcAttachPin(PINO_BRACO_ESQUERDO, CANAL_ESQUERDO);
#endif
}

void loop() {
  // Posição inicial: Direito = 0, Esquerdo = 180
  moverBraco(PINO_BRACO_DIREITO,  CANAL_DIREITO,  "Braco Direito",  DIREITO_INICIAL);
  moverBraco(PINO_BRACO_ESQUERDO, CANAL_ESQUERDO, "Braco Esquerdo", ESQUERDO_INICIAL);
  delay(ATRASO_MOVIMENTO_MS);

  // Posição máxima: Direito = 180, Esquerdo = 0
  moverBraco(PINO_BRACO_DIREITO,  CANAL_DIREITO,  "Braco Direito",  DIREITO_MAXIMO);
  moverBraco(PINO_BRACO_ESQUERDO, CANAL_ESQUERDO, "Braco Esquerdo", ESQUERDO_MAXIMO);
  delay(ATRASO_MOVIMENTO_MS);
}
