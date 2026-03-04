#include <ArduinoTsUnb.h>
using namespace TsUnbLib::Arduino;

// ==========================================
// PARAMÈTRES OPTIMISÉS (Basés sur l'architecture FEC MIOTY)
// ==========================================
// Règle d'or : On se place juste au-dessus du seuil de perte de 50%
// pour forcer le décodage complet de Viterbi avant l'échec cryptographique.
uint8_t  RATIO_FRAGMENTS_EMIS   = 55;   // 55% de fragments envoyés
uint16_t DELAI_INTER_PATTERN_MS = 100;  // Duty Cycle 
#define  TRANSMIT_PWR             10

#define MAC_EUI64_VAL       0xA0,0xB1,0xC2,0xD3,0xE4,0xF5,0x00,0x01
#define MAC_NETWORK_KEY_VAL 0x9F,0x2A,0x6C,0x8D,0x10,0xBE,0x34,0x75,0xA1,0xC4,0xE8,0x09,0xD2,0xF6,0xB3,0xAA

TsUnb_EU1_LowLatency_Rfm69w_t<10> TsUnb_Node;

static constexpr uint16_t MAX_BURSTS = 48;
using Burst_t = TsUnbLib::TsUnb::RadioBurst<2, 2>; 
static Burst_t bursts[MAX_BURSTS];

void setup() {
  Serial.begin(115200);
  delay(200);
  pinMode(LED_BUILTIN, OUTPUT);

  TsUnb_Node.init();
  TsUnb_Node.Tx.setTxPower(TRANSMIT_PWR);
  TsUnb_Node.Mac.setNetworkKey(MAC_NETWORK_KEY_VAL);
  TsUnb_Node.Mac.setAddress(MAC_EUI64_VAL);
  TsUnb_Node.Mac.extPkgCnt = initExtPkgCnt();

  Serial.println(F("=== ETAPE 4 : GENERATEUR PSEUDO-MIOTY (OPTIMISE FEC) ==="));
}

void loop() {
  digitalWrite(LED_BUILTIN, HIGH);
  
  // 0. Réinitialisation propre des bursts
  for(uint16_t i = 0; i < MAX_BURSTS; i++) {
    bursts[i] = Burst_t(); 
  }

  // 1. PAYLOAD DYNAMIQUE
  char msg[24];
  snprintf(msg, sizeof(msg), "MiotyLoad_%lu", (unsigned long)TsUnb_Node.Mac.extPkgCnt);
  uint16_t payloadLen = strlen(msg);

  // 2. ENCODAGE MAC & PHY
  uint16_t mpduLen = TsUnb_Node.Mac.MPDU_Length(payloadLen, false);
  uint8_t mpdu[mpduLen];
  TsUnb_Node.Mac.encode(mpdu, (const uint8_t*)msg, payloadLen, false, 0); 

  TsUnbLib::TsUnb::Phy<14224261, 14222623, 39, 39, TsUnbLib::TsUnb::TsUnb_UPG3, 3, Burst_t> phy;
  
  uint16_t numBursts = phy.numRadioBursts(mpduLen);
  uint32_t freqReg = phy.encode(bursts, mpdu, mpduLen, phy.getTsmaPattern(TsUnb_Node.Mac.getCounter()-1), 0);

  if (freqReg == 0) return;

  // 3. SABOTAGE SIGNATURE (Étape 4) - ACTIF !
  // On corrompt la donnée pour que le CMAC échoue APRÈS le lourd processus de correction FEC.
  uint8_t* rawData = (uint8_t*)bursts[0].getBurst();
  rawData[0] ^= 0xFF; 

  // 4. PUNCTURING : Application du Ratio d'émission (55%)
  uint16_t fragments_envoyes = 1; 
  
  for (uint16_t i = 1; i < numBursts; i++) {
    if (random(100) >= RATIO_FRAGMENTS_EMIS) {
      bursts[i].puncture(); 
    } else {
      fragments_envoyes++;
    }
  }

  // 5. ÉMISSION
  TsUnb_Node.Tx.transmit(bursts, numBursts, freqReg);

  digitalWrite(LED_BUILTIN, LOW);

  Serial.print(F("Trame Cnt:")); Serial.print((unsigned long)(TsUnb_Node.Mac.extPkgCnt - 1));
  Serial.print(F(" | Fragments emis: ")); Serial.print(fragments_envoyes);
  Serial.print(F("/")); Serial.println(numBursts);

  updateExtPkgCnt(TsUnb_Node.Mac.extPkgCnt);
  delay(DELAI_INTER_PATTERN_MS);
}