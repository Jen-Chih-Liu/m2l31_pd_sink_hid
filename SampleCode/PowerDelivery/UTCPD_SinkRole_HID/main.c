/**************************************************************************//**
 * @file     main.c
 * @version  V1.00
 * @brief    UTCPD Sink Role + USB HID Transfer combined sample.
 *           Demonstrates USB Type-C Power Delivery Sink negotiation together
 *           with a USB HID device on the same M2L31 MCU.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (C) 2022-2023 Nuvoton Technology Corp. All rights reserved.
 *****************************************************************************/
#include <stdio.h>
#include "NuMicro.h"
#include "utcpdlib.h"
#include "hid_transfer.h"

/*---------------------------------------------------------------------------*/
/* USB crystal-less trim support                                              */
/*---------------------------------------------------------------------------*/
#define CRYSTAL_LESS        1
#define TRIM_INIT           (SYS_BASE+0x10C)

/*---------------------------------------------------------------------------*/
/* ADC / ACMP feature selection (same as original UTCPD project)             */
/*---------------------------------------------------------------------------*/
#define ADC_INIT

/*---------------------------------------------------------------------------*/
/* Crystal-less trim state (initialised before USB enumeration)              */
/*---------------------------------------------------------------------------*/
#if CRYSTAL_LESS
static uint32_t s_u32TrimInit = 0;
#endif

/*---------------------------------------------------------------------------*/
/* UTCPD alert ISR – delegates to the PD protocol stack                      */
/*---------------------------------------------------------------------------*/
void UTCPD_IRQHandler(void)
{
    uint32_t port = 0;
    tcpci_tcpc_alert(port);
}

/*---------------------------------------------------------------------------*/
/* System clock and pin-mux initialisation                                   */
/*---------------------------------------------------------------------------*/
void SYS_Init(void)
{
    /* Unlock protected registers */
    SYS_UnlockReg();

    /* PCLK dividers: APB0 = HCLK/2, APB1 = HCLK/4 */
    CLK->PCLKDIV = (CLK_PCLKDIV_APB0DIV_DIV2 | CLK_PCLKDIV_APB1DIV_DIV4);

    /* Enable LIRC (needed by UTCPD internal timing) */
    CLK_EnableXtalRC(CLK_PWRCTL_LIRCEN_Msk);

    /* Enable HIRC (12 MHz) */
    CLK_EnableXtalRC(CLK_PWRCTL_HIRCEN_Msk);
    CLK_WaitClockReady(CLK_STATUS_HIRCSTB_Msk);

    /* ------------------------------------------------------------------ */
    /* Set core clock to 72 MHz (PLL driven from HIRC) – required for USB */
    /* ------------------------------------------------------------------ */
    CLK_SetCoreClock(FREQ_72MHZ);
    SystemCoreClockUpdate();

    /* Enable HIRC48M for crystal-less USB operation */
    CLK_EnableXtalRC(CLK_PWRCTL_HIRC48MEN_Msk);
    CLK_WaitClockReady(CLK_STATUS_HIRC48MSTB_Msk);

    /* USB device clock: HIRC48M / 1 = 48 MHz */
    CLK_SetModuleClock(USBD_MODULE, CLK_CLKSEL0_USBSEL_HIRC48M, CLK_CLKDIV0_USB(1));
    CLK_EnableModuleClock(USBD_MODULE);

    /* Enable GPIO module clocks */
    CLK_EnableModuleClock(GPA_MODULE);
    CLK_EnableModuleClock(GPB_MODULE);
    CLK_EnableModuleClock(GPC_MODULE);
    CLK_EnableModuleClock(GPD_MODULE);
    CLK_EnableModuleClock(GPE_MODULE);
    CLK_EnableModuleClock(GPF_MODULE);
    CLK_EnableModuleClock(GPG_MODULE);
    CLK_EnableModuleClock(GPH_MODULE);

    /* UART0 clock */
    CLK_EnableModuleClock(UART0_MODULE);
    CLK_SetModuleClock(UART0_MODULE, CLK_CLKSEL4_UART0SEL_HIRC, CLK_CLKDIV0_UART0(1));

    /* UTCPD clock */
    CLK_EnableModuleClock(UTCPD0_MODULE);

    /* Timer 0 – 1 ms system tick for PD stack */
    CLK_EnableModuleClock(TMR0_MODULE);
    CLK_SetModuleClock(TMR0_MODULE, CLK_CLKSEL1_TMR0SEL_HIRC, 0);

    /* Timer 1 – 10 ms EADC trigger for VBUS/VCONN measurement */
    CLK_EnableModuleClock(TMR1_MODULE);
    CLK_SetModuleClock(TMR1_MODULE, CLK_CLKSEL1_TMR1SEL_HIRC, 0);

    /* EADC clock */
    CLK_SetModuleClock(EADC0_MODULE, CLK_CLKSEL0_EADC0SEL_HIRC, CLK_CLKDIV0_EADC0(8));
    CLK_EnableModuleClock(EADC0_MODULE);

    /*----------------------------------------------------------------------*/
    /* Pin multi-function configuration                                     */
    /*----------------------------------------------------------------------*/

    /* UART0: PB12=RXD, PB13=TXD */
    SYS->GPB_MFP3 = (SYS->GPB_MFP3 & ~(SYS_GPB_MFP3_PB12MFP_Msk | SYS_GPB_MFP3_PB13MFP_Msk)) |
                    (SYS_GPB_MFP3_PB12MFP_UART0_RXD | SYS_GPB_MFP3_PB13MFP_UART0_TXD);

#ifdef ADC_INIT
    /* PB2 / PB3 – EADC inputs (VBUS / VCONN measurement) */
    GPIO_SetMode(PB, BIT2, GPIO_MODE_INPUT);
    GPIO_SetMode(PB, BIT3, GPIO_MODE_INPUT);
    SYS->GPB_MFP0 = (SYS->GPB_MFP0 & ~(SYS_GPB_MFP0_PB2MFP_Msk | SYS_GPB_MFP0_PB3MFP_Msk)) |
                    (SYS_GPB_MFP0_PB2MFP_EADC0_CH2 | SYS_GPB_MFP0_PB3MFP_EADC0_CH3);
    GPIO_DISABLE_DIGITAL_PATH(PB, BIT2 | BIT3);
#endif

    /* UTCPD CC1 / CC2 */
    SYS->GPC_MFP0 = (SYS->GPC_MFP0 & ~(SYS_GPC_MFP0_PC0MFP_Msk | SYS_GPC_MFP0_PC1MFP_Msk)) |
                    (SYS_GPC_MFP0_PC0MFP_UTCPD0_CC1 | SYS_GPC_MFP0_PC1MFP_UTCPD0_CC2);

    /* UTCPD DBCC1 / DBCC2 */
    SYS->GPC_MFP0 = (SYS->GPC_MFP0 & ~(SYS_GPC_MFP0_PC2MFP_Msk | SYS_GPC_MFP0_PC3MFP_Msk)) |
                    (SYS_GPC_MFP0_PC2MFP_UTCPD0_CCDB1 | SYS_GPC_MFP0_PC3MFP_UTCPD0_CCDB2);

    /* UTCPD external interrupt inputs (INT0 / INT1) */
    SYS->GPB_MFP1 = (SYS->GPB_MFP1 & ~(SYS_GPB_MFP1_PB5MFP_Msk | SYS_GPB_MFP1_PB4MFP_Msk)) |
                    (SYS_GPB_MFP1_PB5MFP_INT0 | SYS_GPB_MFP1_PB4MFP_INT1);

    /* UTCPD VBSRCEN (PA2) */
    SYS->GPA_MFP0 = (SYS->GPA_MFP0 & ~SYS_GPA_MFP0_PA2MFP_Msk) | SYS_GPA_MFP0_PA2MFP_UTCPD0_VBSRCEN;

    /* UTCPD VBSNKEN (PA3) */
    SYS->GPA_MFP0 = (SYS->GPA_MFP0 & ~SYS_GPA_MFP0_PA3MFP_Msk) | SYS_GPA_MFP0_PA3MFP_UTCPD0_VBSNKEN;

    /* UTCPD FRSTX1 (PC4) / FRSTX2 (PC5) */
    SYS->GPC_MFP1 = (SYS->GPC_MFP1 & ~(SYS_GPC_MFP1_PC4MFP_Msk | SYS_GPC_MFP1_PC5MFP_Msk)) |
                    (SYS_GPC_MFP1_PC4MFP_UTCPD0_FRSTX1 | SYS_GPC_MFP1_PC5MFP_UTCPD0_FRSTX2);

    /* UTCPD VCONN enable: VCEN1=PA0, VCEN2=PB0 */
    SYS->GPA_MFP0 = (SYS->GPA_MFP0 & ~SYS_GPA_MFP0_PA0MFP_Msk) | SYS_GPA_MFP0_PA0MFP_UTCPD0_VCNEN1;
    SYS->GPB_MFP0 = (SYS->GPB_MFP0 & ~SYS_GPB_MFP0_PB0MFP_Msk) | SYS_GPB_MFP0_PB0MFP_UTCPD0_VCNEN2;

    /* UTCPD VCONN discharge – PA1 driven low by GPIO (don't force discharge) */
    SYS->GPA_MFP0 = (SYS->GPA_MFP0 & ~(SYS_GPA_MFP0_PA0MFP_Msk | SYS_GPA_MFP0_PA1MFP_Msk));
    GPIO_SetMode(PA, BIT1, GPIO_MODE_OUTPUT);

    /* Select USB D+ / D- to Device mode */
    SYS->USBPHY = (SYS->USBPHY & ~SYS_USBPHY_USBROLE_Msk) | SYS_USBPHY_USBEN_Msk | SYS_USBPHY_SBO_Msk;

    /* USB Device pins: PA12=VBUS, PA13=D-, PA14=D+, PA15=OTG_ID */
    SYS->GPA_MFP3 &= ~(SYS_GPA_MFP3_PA12MFP_Msk | SYS_GPA_MFP3_PA13MFP_Msk |
                        SYS_GPA_MFP3_PA14MFP_Msk | SYS_GPA_MFP3_PA15MFP_Msk);
    SYS->GPA_MFP3 |= (SYS_GPA_MFP3_PA12MFP_USB_VBUS | SYS_GPA_MFP3_PA13MFP_USB_D_N |
                       SYS_GPA_MFP3_PA14MFP_USB_D_P  | SYS_GPA_MFP3_PA15MFP_USB_OTG_ID);
}

/*---------------------------------------------------------------------------*/
/* Timer 0 – 1 ms base tick for the PD protocol stack                        */
/*---------------------------------------------------------------------------*/
void TIMER0_Init(void)
{
    TIMER_Open(TIMER0, TIMER_PERIODIC_MODE, 1000);
    TIMER_EnableInt(TIMER0);
    NVIC_EnableIRQ(TMR0_IRQn);
    TIMER_Start(TIMER0);
}

/*---------------------------------------------------------------------------*/
/* Timer 1 – 100 Hz EADC trigger for VBUS / VCONN measurement               */
/*---------------------------------------------------------------------------*/
void TIMER1_Init(void)
{
    SYS_ResetModule(TMR1_RST);
    TIMER_Open(TIMER1, TIMER_PERIODIC_MODE, 100);
    TIMER1->TRGCTL |= TIMER_TRGCTL_TRGEADC_Msk;
    TIMER_Start(TIMER1);
}

/*---------------------------------------------------------------------------*/
/* Timer 0 IRQ – advance the PD 1 ms software timer                         */
/*---------------------------------------------------------------------------*/
void TMR0_IRQHandler(void)
{
    UTCPD_TimerBaseInc();
    TIMER_ClearIntFlag(TIMER0);
}

/*---------------------------------------------------------------------------*/
/* Timer 1 IRQ                                                               */
/*---------------------------------------------------------------------------*/
void TMR1_IRQHandler(void)
{
    TIMER_ClearIntFlag(TIMER1);
}

/*---------------------------------------------------------------------------*/
/* UTCPD event callback                                                      */
/*---------------------------------------------------------------------------*/
extern void pd_recovery_snk_pdo(int port);

void UTCPD_Callback(int port, E_UTCPD_PD_EVENT event, uint32_t op)
{
    printf("Callback event = %d\n", event);
    printf("op = %d\n", op);

    /* Recover Sink PDO only on an explicit REQ_PDO ACCEPT (op != 0).
     * op == 0 fires during hard-reset re-negotiation; calling recovery at
     * that point restores pd_snk_pdo while a new request may already have
     * set pd_snk_pdo_backup, causing the library to select the wrong PDO. */
    if(event == UTCPD_PD_SNK_REC_ACCEPT && op != 0)
        pd_recovery_snk_pdo(0);
}

/*---------------------------------------------------------------------------*/
/* PD task – runs the USB PD protocol loop; USB HID handling is interleaved  */
/*---------------------------------------------------------------------------*/
void pd_task(void)
{
    int port = TASK_ID_TO_PD_PORT(task_get_current());

    if(port >= board_get_usb_pd_port_count())
        return;

    /* Install UTCPD callback */
    UTCPD_InstallCallback(port, (utcpd_pvFunPtr*)UTCPD_Callback);

    while(1)
    {
        pd_task_reinit(port);
        VBUS_Sink_Enable(port, 1);

        while(pd_task_loop(port))
        {
            /* ---------------------------------------------------------- */
            /* User tasks – keep each piece < 100 µs                       */
            /* pd_task_loop() must be called every 1 ms                    */
            /* ---------------------------------------------------------- */

#if (CONFIG_COMMAND_SHELL == 1)
            UART_Commandshell(port);
#endif

#if CRYSTAL_LESS
            /* Re-start USB trim if it was disabled */
            if((SYS->HIRCTCTL & SYS_HIRCTCTL_FREQSEL_Msk) != 1)
            {
                if(USBD->INTSTS & USBD_INTSTS_SOFIF_Msk)
                {
                    /* Clear SOF flag */
                    USBD->INTSTS = USBD_INTSTS_SOFIF_Msk;
                    /* Re-enable crystal-less trim */
                    SYS->HIRCTCTL = 0x01;
                    SYS->HIRCTCTL |= SYS_HIRCTCTL_REFCKSEL_Msk |
                                     SYS_HIRCTCTL_BOUNDEN_Msk  |
                                     (8 << SYS_HIRCTCTL_BOUNDARY_Pos);
                }
            }

            /* Disable USB trim on error and recover */
            if(SYS->HIRCTISTS & (SYS_HIRCTISTS_CLKERRIF_Msk | SYS_HIRCTISTS_TFAILIF_Msk))
            {
                M32(TRIM_INIT) = s_u32TrimInit;         /* Restore default trim */
                SYS->HIRCTCTL  = 0;                     /* Disable crystal-less */
                SYS->HIRCTISTS = SYS_HIRCTISTS_CLKERRIF_Msk | SYS_HIRCTISTS_TFAILIF_Msk;
                USBD->INTSTS   = USBD_INTSTS_SOFIF_Msk; /* Clear SOF flag */
            }
#endif  /* CRYSTAL_LESS */

            continue;
        }
    }
}

/*---------------------------------------------------------------------------*/
/* UTCPD hardware initialisation                                             */
/*---------------------------------------------------------------------------*/
void UTCPD_Init(int port)
{
    UTCPD_Open(port);

    /* Do NOT force VCONN discharge – PA1 = 0 */
    PA1 = 0;

    /* Signal polarity configuration */
    UTCPD_vbus_srcen_polarity_active_high(port);
    UTCPD_vbus_snken_polarity_active_high(port);
    UTCPD_frs_tx_polarity_active_high(port);
    UTCPD_vconn_polarity_active_low(port);

    /* External Vref on AVDD33 pin; set sink-disconnect threshold */
    SYS_SetVRef(SYS_VREFCTL_VREF_PIN);
    i2c_write16(port, (uint16_t)0, TCPC_REG_VBUS_SINK_DISCONNECT_THRESH, 108);

    /* External 1/10 voltage divider */
    UTCPD_SetExternalDivider(port, 10);
}

/*---------------------------------------------------------------------------*/
/* Main entry point                                                          */
/*---------------------------------------------------------------------------*/
int main(void)
{
    int32_t port = 0;

    /* Unlock protected registers for Flash cycle control */
    SYS_UnlockReg();
    RMC->CYCCTL = 0x108;

    /* System clock and pin-mux */
    SYS_Init();

    /* UART0 for debug output */
    UART_Open(UART0, 115200);
    printf("UTCPD Sink + USB HID Transfer\n");

    /* Initialise UTCPD (PD Sink) */
    UTCPD_Init(port);

#if (CONFIG_COMMAND_SHELL == 1)
    NVIC_EnableIRQ(UART0_IRQn);
    UART_EnableInt(UART0, UART_INTEN_RDAIEN_Msk);
#endif

    /* Start PD 1 ms base timer */
    TIMER0_Init();

#ifdef ADC_INIT
    /* Start VBUS/VCONN measurement timer and EADC */
    TIMER1_Init();
    EADC_ConfigPins();
    EADC_Init();
#endif

    /* PB1 – non-VBUS discharge pin */
    SYS->GPB_MFP0 = (SYS->GPB_MFP0 & ~(0xFFUL << (1 * 8))) | (0UL << (1 * 8));
    GPIO_ENABLE_DIGITAL_PATH(PB, BIT1);
    GPIO_SetMode(PB, BIT1, GPIO_MODE_OUTPUT);

    /* Enable UTCPD interrupt */
    NVIC_EnableIRQ(UTCPD_IRQn);

    /* ---------------------------------------------------------------------- */
    /* USB HID device initialisation                                           */
    /* ---------------------------------------------------------------------- */
    USBD_Open(&gsInfo, HID_ClassRequest, NULL);
    HID_Init();
    USBD_Start();
    NVIC_EnableIRQ(USBD_IRQn);

#if CRYSTAL_LESS
    /* Save default trim value */
    s_u32TrimInit = M32(TRIM_INIT);

    /* Wait for USB SOF before enabling crystal-less trim */
    //USBD->INTSTS = USBD_INTSTS_SOFIF_Msk;
    //while((USBD->INTSTS & USBD_INTSTS_SOFIF_Msk) == 0);

    /* Enable crystal-less trim */
    SYS->HIRCTCTL |= (SYS_HIRCTCTL_REFCKSEL_Msk | 0x1);
#endif

    /* Run the PD task (never returns) */
    pd_task();

    return 0;
}

/*---------------------------------------------------------------------------*/
/* Hard-fault handler                                                        */
/*---------------------------------------------------------------------------*/
void hard_fault_handler_c(unsigned int *hardfault_args, unsigned lr_value)
{
    (void)hardfault_args;
    (void)lr_value;
    while(1);
}

/*** (C) COPYRIGHT 2022-2023 Nuvoton Technology Corp. ***/
