/*
 * Teste_90.ino
 * Projeto: Otto-Bailarina (ESP32 + Servos SG-90)
 *
 * Objetivo:
 *   Posicionar os servos motores em 90 graus (posição central/neutra) e mantê-los parados.
 *
 * Não requer bibliotecas externas: usa o PWM nativo (LEDC) do ESP32,
 * compatível tanto com o pacote ESP32 v2.x quanto v3.x na Arduino IDE.
 */

// ============================================================================
// CONFIGURAÇÃO DOS MOTORES
// ============================================================================
// Adicione aqui os pinos GPIO dos motores que deseja posicionar em 90 graus.
// Atualmente configurado para a porta D13 (GPIO 13).
const int PINOS_MOTORES[] = { 13 };
const int QTD_MOTORES = sizeof(PINOS_MOTORES) / sizeof(PINOS_MOTORES[0]);

const int ANGULO_FIXO = 180;

// Configuração do sinal PWM para o micro servo SG-90
const int PWM_FREQ_HZ = 50;       // 50 Hz (período de 20.000 us)
const int PWM_RESOLUCAO = 14;     // 14 bits (compatível com todos os modelos de ESP32)
const int PWM_MAX_DUTY = (1 << PWM_RESOLUCAO) - 1;
const int PULSO_MIN_US = 500;     // 0 grau
const int PULSO_MAX_US = 2400;    // 180 graus

int anguloParaDuty(int angulo) {
  angulo = constrain(angulo, 0, 180);
  long pulsoUs = map(angulo, 0, 180, PULSO_MIN_US, PULSO_MAX_US);
  return (int)((pulsoUs * PWM_MAX_DUTY) / 20000L);
}

void moverMotor(int indice, int angulo) {
  angulo = constrain(angulo, 0, 180);
  int duty = anguloParaDuty(angulo);

#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(PINOS_MOTORES[indice], duty);
#else
  ledcWrite(indice, duty);
#endif

  Serial.print("Motor [GPIO ");
  Serial.print(PINOS_MOTORES[indice]);
  Serial.print("] -> ");
  Serial.print(angulo);
  Serial.println(" graus");
}

void setup() {
  Serial.begin(115200);
  delay(300);

  Serial.println();
  Serial.println("=== Posicionar Servos SG-90 em 90 graus (ESP32) ===");

  for (int i = 0; i < QTD_MOTORES; i++) {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcAttach(PINOS_MOTORES[i], PWM_FREQ_HZ, PWM_RESOLUCAO);
#else
    ledcSetup(i, PWM_FREQ_HZ, PWM_RESOLUCAO);
    ledcAttachPin(PINOS_MOTORES[i], i);
#endif
    moverMotor(i, ANGULO_FIXO);
  }
}

void loop() {
  // Mantém os motores parados em 90 graus
}
