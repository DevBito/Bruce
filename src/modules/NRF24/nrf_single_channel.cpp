#include "nrf_single_channel.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "nrf_common.h"
#include <climits> // ULONG_MAX
#include <globals.h>

// Canal maximo do nRF24 (2400..2525 MHz, passo de 1 MHz).
#define NRF_MAX_CHANNEL 125
// Faixa util onde vivem WiFi/BT/BLE/Zigbee (2400..2479 MHz) — usada no scan.
#define NRF_SCAN_CHANNELS 80
// Passadas acumuladas no scan para suavizar o RPD (ruidoso num unico listen).
#define NRF_SCAN_PASSES 16

// Safety timeout do jam. Igual ao nrf_jammer: infinito por escolha do dono.
static constexpr unsigned long NRF_SINGLE_SAFETY_TIMEOUT_MS = ULONG_MAX;

// Configura o radio para "ouvir" (detector de potencia RPD), como o espectro.
static void configureForScan() {
    NRFradio.setAutoAck(false);
    NRFradio.disableCRC();       // aceita qualquer sinal
    NRFradio.setAddressWidth(2); // tatica de reverse engineering (capta ruido)
    const uint8_t noiseAddress[][2] = {
        {0x55, 0x55},
        {0xAA, 0xAA},
        {0xA0, 0xAA},
        {0xAB, 0xAA},
        {0xAC, 0xAA},
        {0xAD, 0xAA}
    };
    for (uint8_t i = 0; i < 6; ++i) { NRFradio.openReadingPipe(i, noiseAddress[i]); }
    NRFradio.setDataRate(RF24_1MBPS);
}

// Varre o espectro 2.4GHz e devolve o canal mais ocupado (maior acumulo de RPD).
static int scanBusiestChannel() {
    uint16_t score[NRF_SCAN_CHANNELS] = {0};

    configureForScan();
    digitalWrite(bruceConfigPins.NRF24_bus.io0, LOW);

    for (int pass = 0; pass < NRF_SCAN_PASSES; pass++) {
        for (int ch = 0; ch < NRF_SCAN_CHANNELS; ch++) {
            NRFradio.setChannel(ch);
            NRFradio.startListening();
            delayMicroseconds(128);
            NRFradio.stopListening();
            if (NRFradio.testRPD()) score[ch]++;
        }
    }

    digitalWrite(bruceConfigPins.NRF24_bus.io0, HIGH);

    int best = 0;
    for (int ch = 1; ch < NRF_SCAN_CHANNELS; ch++) {
        if (score[ch] > score[best]) best = ch;
    }
    return best;
}

// Liga o carrier constante (jam) no canal informado.
static void startJam(int ch) {
    NRFradio.setPALevel(RF24_PA_MAX);
    NRFradio.setAddressWidth(5);
    NRFradio.setPayloadSize(2);
    if (!NRFradio.setDataRate(RF24_2MBPS)) {
        if (!NRFradio.setDataRate(RF24_1MBPS)) { NRFradio.setDataRate(RF24_250KBPS); }
    }
    NRFradio.startConstCarrier(RF24_PA_MAX, ch);
}

// Desliga o carrier e deixa o CE baixo.
static void stopJam() {
    NRFradio.stopConstCarrier();
    digitalWrite(bruceConfigPins.NRF24_bus.io0, LOW);
}

// String de frequencia: "2.437 GHz".
static String freqStr(int ch) { return String(2.400f + ch * 0.001f, 3) + " GHz"; }

void nrf_single_channel() {
    NRF24_MODE mode = nrf_setMode();

    if (!nrf_start(mode) || !CHECK_NRF_SPI(mode)) {
        // Canal unico depende do SPI (const carrier); UART-only nao serve.
        displayError("NRF24 not found", true);
        return;
    }

    // --- Scan de entrada: descobre o canal mais ocupado e ja seleciona. ---
    drawMainBorderWithTitle("NRF SINGLE CH");
    printSubtitle("Scanning 2.4GHz...");
    int channel = scanBusiestChannel();
    int suggested = channel;

    bool jamming = false;
    bool redraw = true;
    unsigned long jamStartMs = 0;
    bool safetyTimeoutReached = false;

    while (true) {
        // Safety timeout (atualmente infinito; o dono ajusta depois).
        if (jamming && (millis() - jamStartMs >= NRF_SINGLE_SAFETY_TIMEOUT_MS)) {
            stopJam();
            jamming = false;
            safetyTimeoutReached = true;
            redraw = true;
        }

        if (redraw) {
            drawMainBorderWithTitle("NRF SINGLE CH", false);
            printSubtitle(jamming ? "JAMMING" : "IDLE");
            padprintln("");
            padprintln("Channel : " + String(channel));
            padprintln("Freq    : " + freqStr(channel));
            padprintln("Busiest : ch" + String(suggested));
            padprintln("Status  : " + String(jamming ? "ON  <<<" : "off"));
            padprintln("");
            padprintln("> Channel: Next/Prev");
            padprintln("> Jam On/Off: Sel");
            padprintln("> Exit: Esc");
            redraw = false;
        }

        // Girar o encoder muda o canal (clampado em 0..125).
        if (check(NextPress)) {
            if (channel < NRF_MAX_CHANNEL) channel++;
            if (jamming) {
                stopJam();
                startJam(channel); // reposiciona o carrier no novo canal
                jamStartMs = millis();
            }
            redraw = true;
        }
        if (check(PrevPress)) {
            if (channel > 0) channel--;
            if (jamming) {
                stopJam();
                startJam(channel);
                jamStartMs = millis();
            }
            redraw = true;
        }

        // Clicar liga/desliga o jam no canal atual.
        if (check(SelPress)) {
            if (jamming) {
                stopJam();
                jamming = false;
            } else {
                startJam(channel);
                jamming = true;
                jamStartMs = millis();
            }
            redraw = true;
        }

        if (check(EscPress)) break;

        vTaskDelay(pdMS_TO_TICKS(5));
    }

    if (jamming) stopJam();

    if (safetyTimeoutReached) { displayWarning("Safety timeout reached", true); }
}
