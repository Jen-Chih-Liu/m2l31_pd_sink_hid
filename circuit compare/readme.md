# M2L31 Type-C 腳位比較 (NuMaker_M2L31KI vs NuMaker_M2L31SG)

本文件比較了 `NuMaker_M2L31KI_V3.0_Schematic.pdf` 與 `NuMaker_M2L31SG_V1.0_Schematic.pdf` 兩份電路圖中，M2L31 微控制器所使用的 USB Type-C 線路腳位。（已跳過第一頁的 Nu-Link2-Me 電路）

## 1. NuMaker_M2L31KI_V3.0 (M2L31KIDAE)
* **Type-C 連接器**: 24-Pin SMD Type-C (型號: 12401548E4#2A)
* **M2L31 Type-C 相關腳位**:
  * **USB_D+**: PA.14 (`PA.14/UART0_TXD/.../USB_D+/...`)
  * **USB_D-**: PA.13 (`PA.13/UART4_RXD/.../USB_D-/...`)
  * **USB_VBUS**: PA.12 (`PA.12/UART4_TXD/.../USB_VBUS/...`)
  * **CC1 (UTCPD0_CC1)**: PC.0 (`PC.0/EBI_AD0/.../UTCPD0_CC1/...`)
  * **CC2 (UTCPD0_CC2)**: PC.1 (`PC.1/EBI_AD1/.../UTCPD0_CC2/...`)
  * **VBUS_SEN (電壓偵測)**: PB.15 (`PB.15/EADC0_CH15/.../UTCPD0_VBSNKEN/...`) - 透過分壓電路偵測 VBUS 電壓

## 2. NuMaker_M2L31SG_V1.0 (M2L31SG4AE)
* **Type-C 連接器**: 16-Pin Type-C (型號: USB_TYPE_C_16PIN)
* **M2L31 Type-C 相關腳位**:
  * **USB_D+**: PA.14 (`PA.14/UART0_TXD/.../USB_D+/...`)
  * **USB_D-**: PA.13 (`PA.13/UART4_RXD/.../USB_D-/...`)
  * **USB_VBUS**: PA.12 (`PA.12/UART4_TXD/.../USB_VBUS/...`)
  * **CC1 (UTCPD0_CC1)**: PC.0 (`PC.0/EBI_AD0/.../UTCPD0_CC1/...`)
  * **CC2 (UTCPD0_CC2)**: PC.1 (`PC.1/EBI_AD1/.../UTCPD0_CC2/...`)
  * **VBUS_SEN (電壓偵測)**: PB.15 (`PB.15/EADC0_CH15/.../UTCPD0_VBSNKEN/...`) - 透過分壓電路偵測 VBUS 電壓

## 比較總結
1. **MCU 腳位完全一致**：兩張開發板的 M2L31 晶片在 Type-C 功能 (D+, D-, VBUS, CC1, CC2, VBUS 偵測) 所使用的 GPIO 腳位是完全相同的。
2. **Type-C 連接器差異**：
   * `M2L31KI_V3.0` 使用了完整的 **24-Pin Type-C** 接口（保留了 RX/TX 高速訊號腳位，雖然在此 USB 2.0 應用中未接）。
   * `M2L31SG_V1.0` 採用了簡化的 **16-Pin Type-C** 接口（僅包含 VBUS, GND, CC, DP, DN，適合僅需 USB 2.0 的應用，成本較低且較易焊接）。
