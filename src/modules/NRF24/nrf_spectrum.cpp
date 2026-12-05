#include "nrf_spectrum.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/spectrum_plot.h"

#define CHANNELS 126 // 0..125 = banda completa 2.400..2.525 GHz
uint8_t channel[CHANNELS];

// The RPD accumulator settles toward 125, so that is full scale for the plot.
#define NRF_FULL_SCALE 125

// Janela de escuta por canal. 128us e o valor classico dos scanners de nRF24
// (CE alto por ~128us e le o RPD). A "amplitude" NAO vem de varias leituras por
// canal (isso so adiciona liga-desliga do radio e atrapalha o RPD): vem da media
// entre frames la embaixo, que converge pra ocupacao do canal ao longo do tempo.
#define NRF_DWELL_US 128

// Sweeps the whole 2.4GHz band once and updates the smoothed per-channel
// levels. Drawing lives in nrf_draw() so the WebUI can scan without a screen.
String scanChannels(bool web) {
    String result = "{";

    uint8_t rpdValues[CHANNELS] = {0};
    digitalWrite(bruceConfigPins.NRF24_bus.io0, LOW);

    for (int i = 0; i < CHANNELS; i++) {
        NRFradio.setChannel(i);
        NRFradio.startListening();
        delayMicroseconds(NRF_DWELL_US);
        NRFradio.stopListening();

        // 1 bit por varredura: qualquer deteccao de potencia vira pico full-scale.
        // A amplitude emerge da media entre frames abaixo (ocupacao ao longo do
        // tempo). Media POR frame (varias leituras rapidas) so churna o radio e
        // deixava o RPD sem latchar -> trace preso no piso de ruido.
        int rpd = NRFradio.testRPD() ? NRF_FULL_SCALE : 0;
        channel[i] = (channel[i] * 3 + rpd) / 4;
        rpdValues[i] = channel[i];
    }

    digitalWrite(bruceConfigPins.NRF24_bus.io0, HIGH);

    if (web) {
        for (int i = 0; i < CHANNELS; i++) {
            if (i > 0) result += ",";
            result += String(rpdValues[i]);
        }
        result += "}";
    }
    return result; // "{1,32,45,...}" with 80 values, for the WebUI
}

// Spreads the 80 channel levels across the plot columns, interpolating between
// carriers so the trace reads as a continuous band instead of 80 blocks.
static void nrf_envelope(const uint8_t *lvl, uint8_t *env, int plotW) {
    for (int i = 0; i < plotW; i++) {
        int32_t pos = (int32_t)i * (CHANNELS - 1) * 256 / (plotW - 1);
        int ci = pos >> 8;
        int frac = pos & 0xff;
        if (ci >= CHANNELS - 1) {
            ci = CHANNELS - 2;
            frac = 256;
        }
        int v = lvl[ci] + (lvl[ci + 1] - lvl[ci]) * frac / 256;
        v = v * 100 / NRF_FULL_SCALE;
        env[i] = (uint8_t)(v < 0 ? 0 : (v > 100 ? 100 : v));
    }
}

void nrf_spectrum() {
    SpectrumPlot plot;
    if (!plot.begin("NRF Spectrum", true)) { // true = colourmap estilo SDR/GQRX
        displayError("Out of memory", true);
        return;
    }

    const int plotW = plot.width();
    uint8_t *env = (uint8_t *)malloc(plotW);
    uint8_t *envPeak = (uint8_t *)malloc(plotW);
    uint8_t peak[CHANNELS] = {0};
    if (!env || !envPeak) {
        free(env);
        free(envPeak);
        plot.end();
        displayError("Out of memory", true);
        return;
    }

    // Marcadores de canais conhecidos (nrf ch -> rotulo) ao longo da banda:
    // WiFi 2.4: ch1=2412(nrf12), ch6=2437(nrf37), ch11=2462(nrf62)
    // BLE adv : ch37=2402(nrf2), ch38=2426(nrf26), ch39=2480(nrf80)
    const int markerCh[] = {2, 12, 26, 37, 62, 80};
    const char *markerLbl[] = {"B37", "W1", "B38", "W6", "W11", "B39"};
    const int tickCount = sizeof(markerCh) / sizeof(markerCh[0]);
    int cols[tickCount];
    String labels[tickCount];
    for (int i = 0; i < tickCount; i++) {
        cols[i] = markerCh[i] * (plotW - 1) / (CHANNELS - 1);
        labels[i] = markerLbl[i];
    }
    plot.ruler(cols, labels, tickCount);
    plot.status("starting radio...");

    if (!nrf_start(NRF_MODE_SPI)) { // This function only works on SPI
        Serial.println("Fail Starting radio");
        free(env);
        free(envPeak);
        plot.end();
        displayError("NRF24 not found");
        delay(500);
        return;
    }

    NRFradio.setAutoAck(false);
    NRFradio.disableCRC();       // accept any signal we find
    NRFradio.setAddressWidth(2); // a reverse engineering tactic (not typically recommended)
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

    uint32_t lastFrame = 0, lastRow = 0;
    while (!check(EscPress)) {
        scanChannels();

        int maxCh = 0;
        for (int i = 0; i < CHANNELS; i++) {
            if (channel[i] > peak[i]) peak[i] = channel[i];
            else if (peak[i]) peak[i]--; // slow decay keeps the hold line readable
            if (channel[i] > channel[maxCh]) maxCh = i;
        }

        // A full sweep is far quicker than the panel needs to be repainted, so
        // cap the redraw rate and let the radio keep integrating in between.
        if (millis() - lastFrame >= 40) {
            lastFrame = millis();
            nrf_envelope(channel, env, plotW);
            nrf_envelope(peak, envPeak, plotW);

            // highlight the busiest carrier and its immediate neighbours
            int hlC = maxCh * (plotW - 1) / (CHANNELS - 1);
            int hlSpan = (2 * (plotW - 1)) / (CHANNELS - 1);
            plot.trace(env, envPeak, hlC - hlSpan, hlC + hlSpan);

            if (millis() - lastRow >= 120) {
                lastRow = millis();
                plot.pushRow(env);
                plot.status(
                    "peak ch" + String(maxCh) + "  " + String(2.400f + maxCh * 0.001f, 3) + "GHz  " +
                    String(env[hlC]) + "%"
                );
            }
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }

    NRFradio.stopListening();
    NRFradio.powerDown();
    free(env);
    free(envPeak);
    plot.end();
    delay(250);
}
