# UTCPD_SinkRole_HID 範例說明

## 概述

本範例示範在 Nuvoton **M2L31** MCU 上同時運行：

- **USB Type-C Power Delivery (PD) Sink 協議** —— 透過內建 UTCPD 控制器向 Source 端協商所需電壓/電流。
- **USB HID Transfer 裝置** —— MCU 同時作為 USB HID 裝置，支援 Host 端讀寫 Flash 資料的 HID 指令協議。

兩者共用同一顆 M2L31，USB D+/D- 接腳作為 HID 裝置，CC1/CC2 接腳作為 PD 協商通道。

---

## 硬體需求

| 項目 | 說明 |
|------|------|
| 開發板 | NuMaker-M2L31 |
| 連線介面 | USB Type-C（CC 線）連接 PD Source |
| 偵錯介面 | UART0（PB12=RXD, PB13=TXD），115200 bps |
| HID 測試工具 | `Tool/HIDTransferTest/` Windows 應用程式 |

### 接腳定義

| 接腳 | 功能 |
|------|------|
| PC0 | UTCPD0_CC1 |
| PC1 | UTCPD0_CC2 |
| PC2 | UTCPD0_CCDB1 |
| PC3 | UTCPD0_CCDB2 |
| PA0 | UTCPD0_VCNEN1（VCONN 致能 1） |
| PB0 | UTCPD0_VCNEN2（VCONN 致能 2） |
| PA1 | VCONN 放電控制（GPIO 輸出，低電位） |
| PA2 | UTCPD0_VBSRCEN（VBUS Source 致能） |
| PA3 | UTCPD0_VBSNKEN（VBUS Sink 致能） |
| PC4 | UTCPD0_FRSTX1（Fast Role Swap TX1） |
| PC5 | UTCPD0_FRSTX2（Fast Role Swap TX2） |
| PB15 | EADC0_CH15（VBUS 電壓量測） |
| PB2 | EADC0_CH2（VBUS 輔助量測） |
| PB3 | EADC0_CH3（VCONN 電壓量測） |
| PB12 | UART0_RXD |
| PB13 | UART0_TXD |
| PA12 | USB_VBUS |
| PA13 | USB_D- |
| PA14 | USB_D+ |
| PA15 | USB_OTG_ID |

---

## 系統時脈配置

| 模組 | 時脈來源 | 頻率 |
|------|---------|------|
| 核心 (HCLK) | PLL（HIRC 驅動） | 72 MHz |
| UART0 | HIRC | 12 MHz |
| USB Device | HIRC48M | 48 MHz |
| Timer0（PD tick） | HIRC | 12 MHz |
| Timer1（ADC 觸發） | HIRC | 12 MHz |
| EADC0 | HIRC / 8 | 1.5 MHz |
| UTCPD0 | — | — |

> USB 使用 **Crystal-less** 模式（HIRC48M），透過 SOF 封包自動校準 USB 時脈，無需外部石英振盪器。

---

## 程式碼流程

### 1. 初始化階段（`main()`）

```
main()
 ├─ SYS_UnlockReg()            解鎖保護暫存器
 ├─ SYS_Init()                 設定系統時脈 (72 MHz) 與所有接腳 Mux
 ├─ UART_Open(UART0, 115200)   開啟 UART0 除錯輸出
 ├─ UTCPD_Init(port)           初始化 UTCPD 硬體
 │    ├─ UTCPD_Open()
 │    ├─ 設定 VBSRCEN / VBSNKEN / FRS / VCONN 極性
 │    ├─ SYS_SetVRef()         設定外部參考電壓 (AVDD33)
 │    └─ 設定 VBUS_SINK_DISCONNECT_THRESH = 108 (×100 mV)
 ├─ NVIC_EnableIRQ(UART0_IRQn) 使能 UART0 中斷（Command Shell 用）
 ├─ TIMER0_Init()              啟動 1 ms PD 計時器基準
 ├─ TIMER1_Init()              啟動 100 Hz EADC 觸發計時器
 ├─ EADC_ConfigPins()          設定 PB15 為 EADC CH15 輸入
 ├─ EADC_Init()                設定 EADC 取樣模組，由 Timer1 觸發
 ├─ NVIC_EnableIRQ(UTCPD_IRQn) 使能 UTCPD Alert 中斷
 ├─ USBD_Open()                初始化 USB Device 控制器
 ├─ HID_Init()                 設定 EP0~EP3 端點緩衝區
 ├─ USBD_Start()               啟動 USB 列舉
 ├─ NVIC_EnableIRQ(USBD_IRQn)  使能 USB 中斷
 └─ pd_task()                  進入 PD 主迴圈（不返回）
```

### 2. PD 主迴圈（`pd_task()`）

```
pd_task()
 ├─ UTCPD_InstallCallback()    安裝 PD 事件回呼函數
 └─ while(1)
      ├─ pd_task_reinit(port)  重新初始化 PD 狀態機
      ├─ VBUS_Sink_Enable()    致能 VBUS Sink 路徑
      └─ while(pd_task_loop()) 每 1 ms 推進 PD 狀態機
           ├─ UART_Commandshell()   處理 UART 指令（若啟用）
           └─ Crystal-less trim 維護
                ├─ 偵測 SOF → 重新啟動 HIRC 校準
                └─ 偵測時脈錯誤 → 關閉校準並回復預設 Trim 值
```

### 3. 中斷服務程序

| ISR | 功能 |
|-----|------|
| `UTCPD_IRQHandler` | 呼叫 `tcpci_tcpc_alert()` 處理 PD 協議 Alert 事件 |
| `TMR0_IRQHandler` | 呼叫 `UTCPD_TimerBaseInc()`，提供 PD stack 1 ms 時間基準 |
| `TMR1_IRQHandler` | 清除 Timer1 旗標（EADC 由硬體自動觸發） |
| `EADC0_INT0_IRQHandler` | 設定 `g_u32AdcIntFlag0`，清除 EADC 中斷旗標 |
| `USBD_IRQHandler` | 處理 USB 所有端點與匯流排事件 |
| `UART0_IRQHandler` | 接收字元至環形緩衝區，`Enter` 鍵觸發指令解析 |

### 4. UTCPD 事件回呼（`UTCPD_Callback`）

當 PD Source 回覆 **ACCEPT** 後（`UTCPD_PD_SNK_REC_ACCEPT` 事件），呼叫 `pd_recovery_snk_pdo()` 恢復原始 Sink PDO 列表。

### 5. USB HID 資料流

```
Host 傳送指令封包 (64 bytes, EP3 OUT)
  └─ EP3_Handler()
       └─ HID_GetOutReport()
            └─ ProcessCommand()
                 ├─ 驗證 Signature (0x43444948 = "HIDC")
                 ├─ 驗證 Checksum
                 └─ 依 Cmd 類型分派：
                      ├─ HID_CMD_ERASE (0x71)  → HID_CmdEraseSectors()
                      ├─ HID_CMD_READ  (0xD2)  → HID_CmdReadPages()
                      ├─ HID_CMD_WRITE (0xC3)  → HID_CmdWritePages()
                      └─ HID_CMD_TEST  (0xB4)  → HID_CmdTest()

Host 讀取回應封包 (64 bytes, EP2 IN)
  └─ EP2_Handler()
       └─ HID_SetInReport()
```

#### HID 指令封包結構（CMD_T，14 bytes）

| 欄位 | 大小 | 說明 |
|------|------|------|
| `u8Cmd` | 1 byte | 指令碼（ERASE/READ/WRITE/TEST） |
| `u8Size` | 1 byte | 資料大小 |
| `u32Arg1` | 4 bytes | 參數 1（如：起始 Sector） |
| `u32Arg2` | 4 bytes | 參數 2（如：Sector 數量） |
| `u32Signature` | 4 bytes | 固定值 `0x43444948` |
| `u32Checksum` | 4 bytes | 封包 Checksum |

---

## UART Shell 指令

當 Keil 專案中定義 `CONFIG_COMMAND_SHELL = 1` 時，UART Command Shell 功能啟用。

**連線設定：** 115200 bps, 8N1，UART0（PB12 RXD / PB13 TXD）

輸入指令後按 **Enter** 執行。

### 指令列表

#### `HELP`
顯示所有可用指令清單。

```
> HELP
PD Command Shell Command List -
<HELP>
<HRESET>
<LSRCCAPS>
<REQ_PDO>
```

---

#### `HRESET`
對連接的 Source 端發送 **Hard Reset**，重置 PD 連線狀態。

```
> HRESET
Issue Hard Reset
```

---

#### `LSRCCAPS`
列出 Source 端所支援的所有 PDO（Power Data Object），顯示可協商的電壓與電流。

```
> LSRCCAPS
================================
Fixed PDO[0] = 5000mV, 3000mA
Fixed PDO[1] = 9000mV, 3000mA
Fixed PDO[2] = 15000mV, 3000mA
Fixed PDO[3] = 20000mV, 5000mA
================================
```

輸出格式：
- **Fixed PDO**：`Fixed PDO[n] = <電壓>mV, <電流>mA`
- **Augmented PDO（PPS）**：`AUG PDO[n] = Max <最高電壓>mV, Min = <最低電壓>mV, Max <最大電流>mA`

---

#### `REQ_PDO <電壓mV> <電流mA>`
向 Source 端請求指定電壓與電流。  
指定的電壓/電流必須符合 `LSRCCAPS` 列出的 Source PDO 之一。

**語法：**
```
REQ_PDO <voltage_mV> <current_mA>
```

**範例：** 請求 9V / 2000mA
```
> REQ_PDO 9000 2000
Req 9000 2000
```

**執行流程：**
1. 備份目前 Sink PDO 列表。
2. 將 Sink PDO[0] 修改為請求的電壓/電流。
3. 呼叫 `pd_request_source_voltage()` 發送 PD Request 訊息。
4. 收到 Source ACCEPT 後（`UTCPD_PD_SNK_REC_ACCEPT` 事件），自動恢復原始 Sink PDO 列表。

**錯誤訊息：**

| 訊息 | 原因 |
|------|------|
| `Requested PDO mismatched` | 指定的電壓/電流在 Source PDO 中找不到匹配項 |
| `The chip does not support PPS requests yet` | Source PDO 為 Augmented（PPS）類型，目前不支援 |

---

## 目錄結構

```
UTCPD_SinkRole_HID/
├── main.c              系統初始化、PD 主迴圈、計時器/中斷設定
├── hid_transfer.c      USB HID 端點處理、HID 指令解析與執行
├── hid_transfer.h      HID 端點定義、VID/PID、函數宣告
├── descriptors.c       USB 裝置/設定/HID/端點描述符
├── ec_adc.c            EADC 初始化（Timer1 觸發，量測 VBUS/VCONN）
├── README.md           本說明文件
└── KEIL/               Keil MDK 專案檔
```

共用檔案（來自 `UTCPD_SinkRole_Numaker/`）：
- `commandshell.c` — UART Command Shell 實作

---

## 編譯與執行

1. 使用 **Keil MDK** 開啟 `KEIL/UTCPD_SinkRole_HID.uvprojx`。
2. 確認 `CONFIG_COMMAND_SHELL` 巨集定義（預設啟用 UART Shell）。
3. 編譯並燒錄至 NuMaker-M2L31 開發板。
4. 連接 UART0（115200 bps）可觀察 PD 狀態輸出並輸入 Shell 指令。
5. 將 USB Type-C 接至支援 PD 的 Source（充電器/Hub），觀察 PD 協商流程。
6. 執行 `Tool/HIDTransferTest/` 工具測試 HID 讀寫功能。

---

## 相關文件

- [Nuvoton M2L31 Technical Reference Manual](https://www.nuvoton.com)
- [USB Type-C Power Delivery Specification Rev 3.1](https://www.usb.org)
- `Library/PowerDeliveryLib/Include/utcpdlib.h` — PD Library API 定義

---

*SPDX-License-Identifier: Apache-2.0*  
*Copyright (C) 2022-2023 Nuvoton Technology Corp. All rights reserved.*
