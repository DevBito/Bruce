#ifndef __NRF_SINGLE_CHANNEL_H
#define __NRF_SINGLE_CHANNEL_H

#include "modules/NRF24/nrf_common.h"
#include <RF24.h>

/*
 * NRF Single Channel
 * ------------------
 * Jammer de canal unico: ao inves de percorrer um array de canais como o
 * nrf_jammer(), trava o carrier constante num unico canal escolhido pelo
 * usuario (0-125). Na entrada faz um scan rapido (RPD) do espectro 2.4GHz e
 * ja sugere o canal mais ocupado, fechando o fluxo "descobrir antes de jammar".
 *
 * Numeracao de canal igual ao nrf_spectrum/nrf_jammer: freq = 2400 + canal MHz.
 *
 * ATENCAO: jamming de 2.4GHz afeta todos ao redor (WiFi, BT, BLE, Zigbee) e e
 * regulado na maioria dos lugares. Use so em ambiente controlado, no seu proprio
 * equipamento. O safety timeout esta em ULONG_MAX (infinito) por escolha do dono.
 */
void nrf_single_channel();

#endif
