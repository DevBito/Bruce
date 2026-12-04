/**
 * @file systeminfo.h
 * @brief System Info - tela ao vivo com bateria, RAM, chip e uptime
 *
 * Tool customizada (primeira experiência mexendo no Bruce).
 * Diferente do showDeviceInfo() nativo (dump estático e rolável),
 * esta tela se atualiza em tempo real ~1x por segundo.
 */

#ifndef __SYSTEMINFO_H__
#define __SYSTEMINFO_H__

// Ponto de entrada chamado pelo menu Others.
void systeminfo_setup();

#endif
