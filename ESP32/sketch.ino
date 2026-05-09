#include <Keypad.h>
#include <LiquidCrystal_I2C.h>
#include <WiFi.h>
#include <ESP32Servo.h>
#include <Wire.h>
#include <PubSubClient.h>

// ========================================
// TIMER MATÉRIEL — Clignotement LED
// ========================================
hw_timer_t* timer = NULL;
portMUX_TYPE timerMux = portMUX_INITIALIZER_UNLOCKED;
volatile bool doitClignoter = false;
volatile bool etatLEDtimer  = false;

void IRAM_ATTR onTimer() {
  portENTER_CRITICAL_ISR(&timerMux);
  doitClignoter = true;
  portEXIT_CRITICAL_ISR(&timerMux);
}

// ========================================
// CONFIGURATION WI-FI
// ========================================
const char* ssid     = "Wokwi-GUEST";
const char* password = "";

// ========================================
// CONFIGURATION MQTT — HiveMQ gratuit
// ========================================
const char* mqtt_server = "broker.hivemq.com";
const int   mqtt_port   = 1883;

// Topics MQTT
// L'app envoie des commandes sur ces topics
// L'ESP32 publie son statut sur ces topics
//  Après — topics uniques avec ton prénom
const char* TOPIC_COMMANDE = "securite/ABC987/commande";
const char* TOPIC_STATUT   = "securite/ABC987/statut";
const char* TOPIC_ALARME   = "securite/ABC987/alarme";

WiFiClient   espClient;
PubSubClient mqtt(espClient);

// ========================================
// SERVO — GPIO 13
// ========================================
Servo servoPorte;
const int SERVO_PIN = 13;
bool porteOuverte   = false;

// ========================================
// LCD I2C — SDA:25  SCL:26
// ========================================
LiquidCrystal_I2C lcd(0x27, 16, 2);

// ========================================
// CLAVIER 4x4
// ========================================
const byte ROWS = 4, COLS = 4;
char keys[ROWS][COLS] = {
  {'1','2','3','A'},
  {'4','5','6','B'},
  {'7','8','9','C'},
  {'*','0','#','D'}
};
byte rowPins[ROWS] = {23, 22, 21, 19};
byte colPins[COLS] = {18,  5, 17, 16};
Keypad keypad = Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);

// ========================================
// BROCHES
// ========================================
const int PIR_PIN   = 2;
const int BUZZER    = 14;
const int LED_ROUGE = 27;

// ========================================
// VARIABLES SYSTÈME
// ========================================
String codeSecret = "1234";
String saisi      = "";
bool alarmeActive  = false;
bool systemeArme   = false;
bool delaiEnCours  = false;
unsigned long debutDelai = 0;
const unsigned long DELAI_MS = 30000;
int secondesRestantes = 30;
int tentatives = 0;
String statutApp = "Systeme desactive";

// ========================================
// CALLBACK MQTT — reçoit les commandes
// Format message : "CMD:code"
// Exemple : "armer:1234" ou "ouvrir:1234"
// ========================================
void callbackMQTT(char* topic, byte* payload, unsigned int length) {
  String message = "";
  for (unsigned int i = 0; i < length; i++) {
    message += (char)payload[i];
  }

  Serial.println("MQTT recu: " + message);

  // Extraire la commande et le code
  // Format attendu : "commande:code" ex: "armer:1234"
  int separateur = message.indexOf(':');
  if (separateur == -1) return;

  String cmd  = message.substring(0, separateur);
  String code = message.substring(separateur + 1);

  // Vérification du code PIN
  if (code != codeSecret) {
    tentatives++;
    String msg = "Code incorrect essai " + String(tentatives) + "/3";
    if (tentatives >= 3) {
      msg = "BLOQUE 10s";
      tone(BUZZER, 3000);
      unsigned long t = millis();
while (millis() - t < 10000) mqtt.loop();
      noTone(BUZZER);
      tentatives = 0;
    }
    mqtt.publish(TOPIC_STATUT, msg.c_str());
    return;
  }

  tentatives = 0;

  if (cmd == "armer") {
    systemeArme  = true;
    alarmeActive = false;
    delaiEnCours = false;
    etatLEDtimer = false;
    statutApp    = "Systeme arme";
    digitalWrite(LED_ROUGE, LOW);
    noTone(BUZZER);
    lcd.clear();
    lcd.print("ARME (via app)");
    mqtt.publish(TOPIC_STATUT, "Systeme arme");

  } else if (cmd == "desarmer") {
    systemeArme  = false;
    alarmeActive = false;
    delaiEnCours = false;
    etatLEDtimer = false;
    statutApp    = "Systeme desactive";
    digitalWrite(LED_ROUGE, LOW);
    noTone(BUZZER);
    lcd.clear();
    lcd.print("DESARME (app)");
    lcd.setCursor(0, 1);
    lcd.print("Appuyez sur A");
    mqtt.publish(TOPIC_STATUT, "Systeme desactive");

  } else if (cmd == "ouvrir") {
    servoPorte.write(90);
    porteOuverte = true;
    statutApp    = "Porte ouverte";
    lcd.clear();
    lcd.print("Porte ouverte");
    lcd.setCursor(0, 1);
    lcd.print("Via application");
    mqtt.publish(TOPIC_STATUT, "Porte ouverte");

  } else if (cmd == "fermer") {
    servoPorte.write(0);
    porteOuverte = false;
    statutApp    = systemeArme ? "Systeme arme" : "Systeme desactive";
    lcd.clear();
    lcd.print("Porte fermee");
    mqtt.publish(TOPIC_STATUT, statutApp.c_str());
  }
}

// ========================================
// CONNEXION MQTT — reconnexion automatique
// ========================================
void connecterMQTT() {
  while (!mqtt.connected()) {
    Serial.println("Connexion MQTT...");
    lcd.clear();
    lcd.print("Connexion MQTT..");

    // ID unique pour éviter les conflits
//  Après — ID fixe et unique
String clientId = "ESP32Securite-ABC123";
    if (mqtt.connect(clientId.c_str())) {
      Serial.println("MQTT connecte !");
      lcd.clear();
      lcd.print("MQTT OK !");

      // S'abonner au topic des commandes
      mqtt.subscribe(TOPIC_COMMANDE);
      Serial.println("Abonne a: " + String(TOPIC_COMMANDE));

      // Publier le statut initial
      mqtt.publish(TOPIC_STATUT, "Systeme desactive");

    } else {
      Serial.println("Echec MQTT, retry dans 3s");
      lcd.clear();
      lcd.print("MQTT echec...");
      delay(3000);
    }
  }
}

// ========================================
// SETUP
// ========================================
void setup() {
  Serial.begin(115200);

  pinMode(PIR_PIN,   INPUT);
  pinMode(BUZZER,    OUTPUT);
  pinMode(LED_ROUGE, OUTPUT);
  digitalWrite(LED_ROUGE, LOW);

  servoPorte.attach(SERVO_PIN);
  servoPorte.write(0);

  Wire.begin(25, 26);
  lcd.init();
  lcd.backlight();
  lcd.print("Connexion WiFi..");

  // Connexion Wi-Fi
  WiFi.begin(ssid, password);
  int essais = 0;
  while (WiFi.status() != WL_CONNECTED && essais < 20) {
    delay(500);
    essais++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("WiFi OK ! IP: " + WiFi.localIP().toString());
    lcd.clear();
    lcd.print("WiFi OK!");
  } else {
    lcd.clear();
    lcd.print("WiFi echoue");
  }

  delay(1000);

  // Configuration MQTT
  mqtt.setServer(mqtt_server, mqtt_port);
  mqtt.setCallback(callbackMQTT);

  // Connexion MQTT
  connecterMQTT();

  delay(1000);
  lcd.clear();
  lcd.print("Systeme securite");
  lcd.setCursor(0, 1);
  lcd.print("Appuyez sur A");

  // Timer matériel pour clignotement LED
  timer = timerBegin(2000);
  timerAttachInterrupt(timer, &onTimer);
  timerAlarm(timer, 1000, true, 0);

  Serial.println("Systeme pret !");
}

// ========================================
// LOOP
// ========================================
void loop() {

  // Maintenir la connexion MQTT active
if (!mqtt.connected()) {
    delay(1000);
    connecterMQTT();
}  mqtt.loop();

  // Clignotement LED via timer matériel
  if (doitClignoter) {
    portENTER_CRITICAL(&timerMux);
    doitClignoter = false;
    portEXIT_CRITICAL(&timerMux);

    if (systemeArme && !alarmeActive && !delaiEnCours) {
      etatLEDtimer = !etatLEDtimer;
      digitalWrite(LED_ROUGE, etatLEDtimer ? HIGH : LOW);
    } else if (alarmeActive) {
      digitalWrite(LED_ROUGE, HIGH);
    } else {
      etatLEDtimer = false;
      digitalWrite(LED_ROUGE, LOW);
    }
  }

  char touche = keypad.getKey();

  // Touche A — Armement / Désarmement
  if (touche == 'A') {
    if (alarmeActive || delaiEnCours) {
      lcd.clear();
      lcd.print("Entrez le code !");
      lcd.setCursor(0, 1);
      lcd.print("A desactive");
      unsigned long t = millis();
      while (millis() - t < 800) mqtt.loop();
      lcd.clear();
      lcd.print("! INTRUSION !");
      lcd.setCursor(0, 1);
      lcd.print("Entrez le code:");
      return;
    }

    systemeArme  = !systemeArme;
    tentatives   = 0;
    saisi        = "";
    etatLEDtimer = false;
    noTone(BUZZER);
    digitalWrite(LED_ROUGE, LOW);

    lcd.clear();
    if (systemeArme) {
      statutApp = "Systeme arme";
      lcd.print("SYSTEME ARME");
      lcd.setCursor(0, 1);
      lcd.print("Surveillance ON");
      mqtt.publish(TOPIC_STATUT, "Systeme arme");
    } else {
      statutApp = "Systeme desactive";
      lcd.print("SYSTEME DESARME");
      lcd.setCursor(0, 1);
      lcd.print("Appuyez sur A");
      mqtt.publish(TOPIC_STATUT, "Systeme desactive");
    }
  }

  // Détection mouvement → délai 30s
  if (systemeArme && digitalRead(PIR_PIN) == HIGH
      && !alarmeActive && !delaiEnCours) {
    delaiEnCours      = true;
    debutDelai        = millis();
    secondesRestantes = 30;
    saisi             = "";
    etatLEDtimer      = true;
    digitalWrite(LED_ROUGE, HIGH);
    statutApp = "Intrusion detectee !";
    lcd.clear();
    lcd.print("Mouvement detecte");
    lcd.setCursor(0, 1);
    lcd.print("Code:    30s");
    mqtt.publish(TOPIC_ALARME, "Intrusion detectee !");
    Serial.println("Mouvement detecte !");
  }

  // Décompte 30s
  if (delaiEnCours && !alarmeActive) {
    unsigned long ecoule = millis() - debutDelai;
    int sRestantes = 30 - (int)(ecoule / 1000);

    if (sRestantes != secondesRestantes && sRestantes >= 0) {
      secondesRestantes = sRestantes;
      lcd.setCursor(6, 1);
      lcd.print(secondesRestantes);
      lcd.print("s  ");
    }

    if (ecoule >= DELAI_MS) {
      delaiEnCours = false;
      alarmeActive = true;
      statutApp    = "ALARME EN COURS !";
      saisi        = "";
      lcd.clear();
      lcd.print("! INTRUSION !");
      lcd.setCursor(0, 1);
      lcd.print("Entrez le code:");
      tone(BUZZER, 1000);
      mqtt.publish(TOPIC_ALARME, "ALARME DECLENCHEE !");
      Serial.println("ALARME DECLENCHEE !");
    }
  }

  // Saisie code clavier physique
  if ((delaiEnCours || alarmeActive) && touche != 0 && touche != 'A') {
    if (touche == '#') {
      saisi.trim();
      String codeSaisi = saisi;
      saisi = "";

      if (codeSaisi == codeSecret) {
        alarmeActive = false;
        delaiEnCours = false;
        systemeArme  = false;
        tentatives   = 0;
        etatLEDtimer = false;
        noTone(BUZZER);
        statutApp = "Systeme desactive";
        digitalWrite(LED_ROUGE, LOW);
        mqtt.publish(TOPIC_STATUT, "Alarme desarmee");

        lcd.clear();
        lcd.print("Code correct !");
        lcd.setCursor(0, 1);
        lcd.print("Alarme desarmee");

        unsigned long t = millis();
        while (millis() - t < 2000) mqtt.loop();

        lcd.clear();
        lcd.print("Systeme securite");
        lcd.setCursor(0, 1);
        lcd.print("Appuyez sur A");

      } else {
        tentatives++;
        lcd.clear();

        if (tentatives >= 3) {
          lcd.print("SYSTEME BLOQUE");
          lcd.setCursor(0, 1);
          lcd.print("Attendre 10s...");
          tone(BUZZER, 3000);
          mqtt.publish(TOPIC_STATUT, "SYSTEME BLOQUE 10s");
          unsigned long tBloc = millis();
          while (millis() - tBloc < 10000) mqtt.loop();
          tentatives = 0;
          noTone(BUZZER);
        } else {
          lcd.print("Code INCORRECT");
          lcd.setCursor(0, 1);
          lcd.print("Essai ");
          lcd.print(tentatives);
          lcd.print("/3");
          tone(BUZZER, 2000);
          unsigned long tErr = millis();
          while (millis() - tErr < 1500) mqtt.loop();
          noTone(BUZZER);
        }

        lcd.clear();
        lcd.print("! INTRUSION !");
        lcd.setCursor(0, 1);
        lcd.print("Entrez le code:");
        if (alarmeActive) tone(BUZZER, 1000);
      }

    } else {
      if (saisi.length() < 4) {
        saisi += touche;
        lcd.setCursor(0, 1);
        lcd.print("                ");
        lcd.setCursor(0, 1);
        for (unsigned int i = 0; i < saisi.length(); i++) {
          lcd.print("*");
        }
      }
    }
  }
}
