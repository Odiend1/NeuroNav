#include <SPI.h>
#include <Adafruit_TinyUSB.h>

// Pin config
#define MOSI_PIN  10
#define MISO_PIN  9
#define SCK_PIN   8
#define CS_PIN    7
#define RESET_PIN 6
#define DRDY_PIN  2

// ADS1299 class
class ADS1299 {
public:
    uint8_t numChannels = 8;

    void begin() {
        pinMode(CS_PIN, OUTPUT);
        pinMode(DRDY_PIN, INPUT);
        pinMode(RESET_PIN, OUTPUT);

        digitalWrite(CS_PIN, HIGH);
        digitalWrite(RESET_PIN, HIGH);

        SPI.begin();
        SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE1));

        reset();
    }

    // Hardware reset pin
    void reset() {
        digitalWrite(RESET_PIN, LOW);
        delay(1);
        digitalWrite(RESET_PIN, HIGH);
        delay(10);

        sendCommand(0x11); // SDATAC (stop continuous data reading)
        delay(1);
    }

    // Send simple command
    void sendCommand(uint8_t cmd) {
        digitalWrite(CS_PIN, LOW);
        SPI.transfer(cmd);
        digitalWrite(CS_PIN, HIGH);
    }

    // Write register
    void writeRegister(uint8_t reg, uint8_t value) {
        digitalWrite(CS_PIN, LOW);
        SPI.transfer(0x40 | reg);
        SPI.transfer(0x00);
        SPI.transfer(value);
        digitalWrite(CS_PIN, HIGH);
    }

    // Read register
    uint8_t readRegister(uint8_t reg) {
        digitalWrite(CS_PIN, LOW);
        SPI.transfer(0x20 | reg);
        SPI.transfer(0x00);
        uint8_t val = SPI.transfer(0x00);
        digitalWrite(CS_PIN, HIGH);
        return val;
    }

    // Configure number of active channels
    void setChannelCount(uint8_t n) {
        numChannels = n;

        for (int i = 0; i < 8; i++) {
            uint8_t reg = 0x05 + i;

            if (i < n) {
                // Enable channel
                writeRegister(reg, 0b01100000); // Gain=24, normal input
            } else {
                // Disable channel
                writeRegister(reg, 0b10000001);
            }
        }
    }

    // Enable SRB2 for all active channels
    void enableSRB2All() {
        for (int i = 0; i < numChannels; i++) {
            uint8_t reg = 0x05 + i;
            uint8_t val = readRegister(reg);
            val |= (1 << 3); // SRB2 bit
            writeRegister(reg, val);
        }
    }

    void start() {
        sendCommand(0x08); // START
        sendCommand(0x10); // RDATAC (start continuous data reading)
    }

    bool dataReady() {
        return digitalRead(DRDY_PIN) == LOW;
    }

    // Read full EEG frame
    void readData(int32_t *channels) {
        uint8_t buffer[27];

        digitalWrite(CS_PIN, LOW);
        for (int i = 0; i < 27; i++) {
            buffer[i] = SPI.transfer(0x00);
        }
        digitalWrite(CS_PIN, HIGH);

        for (int ch = 0; ch < numChannels; ch++) {
            int idx = 3 + ch * 3;

            int32_t val = ((int32_t)buffer[idx] << 16) |
                          ((int32_t)buffer[idx + 1] << 8) |
                          (buffer[idx + 2]);

            // Sign extend 24-bit
            if (val & 0x800000) val |= 0xFF000000;

            channels[ch] = val;
        }
    }
};

ADS1299 ads;
int32_t channelData[8];

void setup() {
    Serial.println("Beginning setup...");

    // Stabilizing floating MCU pins
    for (int pin = 0; pin <= 10; pin++) {
      if (pin != MOSI_PIN &&
          pin != MISO_PIN &&
          pin != SCK_PIN &&
          pin != CS_PIN &&
          pin != RESET_PIN &&
          pin != DRDY_PIN) {

        pinMode(pin, INPUT_PULLDOWN);
      }
    }

    pinMode(LED_BUILTIN, OUTPUT);
    digitalWrite(LED_BUILTIN, LOW);
    
    Serial.begin(115200);
    delay(1000);

    Serial.println("Initializing ADS1299...");

    ads.begin();

    // Waits for ADS to stabilize
    uint8_t id = 0;
    int attempts = 0;

    while (true) {
        id = ads.readRegister(0x00);

        Serial.print("Attempt ");
        Serial.print(attempts);
        Serial.print(" - Device ID: 0x");
        Serial.println(id, HEX);

        if (id != 0x00 && id != 0xFF) {
            Serial.println("ADS1299 detected!");
            break;
        }

        Serial.println("Retrying...");
        
        delay(100);

        attempts++;

        if (attempts > 2500) {
            Serial.println("Too many failed attempts, continuing anyway...");
            break;
        }
    }

    // ADS config
    ads.setChannelCount(8); // CHANGE THIS BASED ON NUMBER OF ELECTRODES CONNECTED
    ads.enableSRB2All();

    ads.start();

    Serial.println("Streaming EEG data...");
}

void loop() {
    if (ads.dataReady()) {
        ads.readData(channelData);

        String packet = String(millis());   

        for (int i = 0; i < ads.numChannels; i++) {
            packet += "," + channelData[i];
            Serial.print(channelData[i]);
            if(i + 1 > ads.numChannels) Serial.print(",");
        }
        Serial.println();
    }
}
