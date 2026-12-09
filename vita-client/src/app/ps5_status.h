// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PV_PS5_STATUS_H
#define PV_PS5_STATUS_H
/* Date of reported third-party PS5 cloud outage, not a global Sony outage. */
static inline const char *pv_ps5_status(unsigned language)
{
    if(language==2||language==3)
        return "Streaming de PS5 indisponível desde 16/11/2026. Estamos trabalhando para restaurá-lo o quanto antes. Pedimos desculpas pelos transtornos.";
    return "PS5 cloud streaming unavailable since November 16, 2026. We are working to restore it as soon as possible. We apologize for the inconvenience.";
}
#endif
