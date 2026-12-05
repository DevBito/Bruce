#include "systeminfo.h"
#include "core/display.h" // tft, drawMainBorderWithTitle, padprintln, cores
#include "core/utils.h"   // getBattery(), formatBytes()
#include <esp_heap_caps.h> // heap_caps_get_largest_free_block (bloco DMA)
#include <globals.h>      // check(), *Press, returnToMenu, tftWidth/Height, FP/FM/LH

// Formata o uptime (millis) em "Xd HH:MM:SS".
static String formatUptime(unsigned long ms) {
    unsigned long totalSec = ms / 1000UL;
    unsigned long days = totalSec / 86400UL;
    unsigned long hours = (totalSec % 86400UL) / 3600UL;
    unsigned long mins = (totalSec % 3600UL) / 60UL;
    unsigned long secs = totalSec % 60UL;

    char buf[32];
    if (days > 0) {
        snprintf(buf, sizeof(buf), "%lud %02lu:%02lu:%02lu", days, hours, mins, secs);
    } else {
        snprintf(buf, sizeof(buf), "%02lu:%02lu:%02lu", hours, mins, secs);
    }
    return String(buf);
}

// Desenha o conteúdo da tela (borda + todos os campos).
static void drawSystemInfo() {
    drawMainBorderWithTitle("SYSTEM INFO");

    tft.setTextSize(FP);
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);

    padprintln("");

    // --- Energia ---
    padprintln("[POWER]");
    padprintln("Battery: " + String(getBattery()) + "%");
    padprintln("");

    // --- Memória ---
    padprintln("[MEMORY]");
    padprintln("Heap free: " + formatBytes(ESP.getFreeHeap()));
    padprintln("Heap total: " + formatBytes(ESP.getHeapSize()));
    // Maior bloco DMA interno contiguo: e o que o BLE/WiFi precisam p/ iniciar
    // (>= 48 KB p/ BLE). Se cair abaixo disso, aparece "Low RAM".
    padprintln("DMA free: " + formatBytes(heap_caps_get_free_size(MALLOC_CAP_DMA)));
    padprintln("DMA block: " + formatBytes(heap_caps_get_largest_free_block(MALLOC_CAP_DMA)));
    if (ESP.getPsramSize() > 0) {
        padprintln("PSRAM free: " + formatBytes(ESP.getFreePsram()));
        padprintln("PSRAM total: " + formatBytes(ESP.getPsramSize()));
    }
    padprintln("");

    // --- Chip ---
    padprintln("[CHIP]");
    padprintln("Model: " + String(ESP.getChipModel()));
    padprintln("Cores: " + String(ESP.getChipCores()));
    padprintln("CPU: " + String(ESP.getCpuFreqMHz()) + " MHz");
    padprintln("Flash: " + formatBytes(ESP.getFlashChipSize()));
    padprintln("");

    // --- Uptime ---
    padprintln("[UPTIME]");
    padprintln(formatUptime(millis()));
    padprintln("");

    tft.setTextColor(bruceConfig.secColor, bruceConfig.bgColor);
    padprintln("[ESC] to exit");
}

void systeminfo_setup() {
    drawSystemInfo();

    unsigned long lastRefresh = millis();
    for (;;) {
        // Sai no botão ESC (padrão das tools do Bruce).
        if (check(EscPress)) {
            returnToMenu = true;
            break;
        }

        // Redesenha ~1x por segundo para atualizar os valores ao vivo.
        if (millis() - lastRefresh >= 1000) {
            drawSystemInfo();
            lastRefresh = millis();
        }

        vTaskDelay(pdMS_TO_TICKS(20)); // cede CPU, mantém a UI responsiva
    }

    delay(150);
}
