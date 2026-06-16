/**************************************************************************//**
 * @file     ec_adc.c
 * @version  V0.10
 * @brief    Timer-triggered EADC for periodic VBUS/VCONN voltage measurement.
 *           Modified for UTCPD_SinkRole_HID: PA12 digital path is kept
 *           enabled because PA12 is used as the USBD VBUS detection pin.
 *
 * SPDX-License-Identifier: Apache-2.0
 * @copyright (C) 2019-2023 Nuvoton Technology Corp. All rights reserved.
 ****************************************************************************/
#include <stdio.h>
#include "NuMicro.h"
#include "utcpdlib.h"

volatile uint32_t g_u32AdcIntFlag0;
volatile uint32_t g_u32AdcIntFlag1;

void EADC0_INT0_IRQHandler(void)
{
    g_u32AdcIntFlag0 = 1;
    EADC_CLR_INT_FLAG(EADC, EADC_STATUS2_ADIF0_Msk);
}

void EADC0_INT1_IRQHandler(void)
{
    g_u32AdcIntFlag1 = 1;
    EADC_CLR_INT_FLAG(EADC, EADC_STATUS2_ADIF1_Msk);
}

void EADC_ConfigPins(void)
{
    /* PB15 – analogue input for VBUS voltage measurement */
    GPIO_SetMode(PB, BIT15, GPIO_MODE_INPUT);

    SYS->GPB_MFP3 = (SYS->GPB_MFP3 & ~SYS_GPB_MFP3_PB15MFP_Msk) |
                    SYS_GPB_MFP3_PB15MFP_EADC0_CH15;

    GPIO_DISABLE_DIGITAL_PATH(PB, BIT15);
}

void EADC_Init(void)
{
    /* Single-ended mode */
    EADC_Open(EADC, EADC_CTL_DIFFEN_SINGLE_END);

    /* Sample module 0: EADC CH15 (PB15), triggered by Timer 1 */
    EADC_ConfigSampleModule(EADC, 0, EADC_TIMER1_TRIGGER, 15);
    EADC_SetExtendSampleTime(EADC, 0, 0x80);

    /* Enable sample-module 0 interrupt */
    EADC_ENABLE_INT(EADC, BIT0);
    EADC_ENABLE_SAMPLE_MODULE_INT(EADC, 0, BIT0);
    NVIC_EnableIRQ(EADC0_INT0_IRQn);

    /* NOTE: PA12 is intentionally left as a digital pin so that the USBD
     * peripheral can use it as the USB VBUS sense input.  The UTCPD VBUS
     * voltage is measured via PB15 / EADC CH15 above.                   */

    /* Route EADC CH15 → UTCPD VBUS measurement, CH3 → VCONN measurement */
    UTCPD->MUXSEL = (UTCPD->MUXSEL &
                     ~(UTCPD_MUXSEL_ADCSELVB_Msk | UTCPD_MUXSEL_ADCSELVC_Msk)) |
                    ((15 << UTCPD_MUXSEL_ADCSELVB_Pos) |
                     (3  << UTCPD_MUXSEL_ADCSELVC_Pos));
}
