# ESP32-C6

The STM32F407 controls the ESP32-C6 over USART2 using Espressif ESP-AT
firmware. UART: **115200 baud, 8-N-1**. Connect STM32 PA2 to ESP RX, PA3 to
ESP TX, and join grounds. See [`PINS.md`](PINS.md).

ESP-AT custom repository: https://github.com/ckt1031/esp-at/tree/product/v4.2.0.0
Branch: `product/v4.2.0.0` (ESP32-C6 support).

## Commands

On startup, the STM32 sends these CRLF-terminated commands. The comments explain
each command; do not send them to the module.

```bash
# Reset; wait for ready
AT+RST
# Disable command echo
ATE0
# Start BLE server
AT+BLEINIT=2
# Set device name
AT+BLENAME="ELEC3300 Player BLE"
# Set advertising parameters
AT+BLEADVPARAM=50,50,0,0,7,0,,
# Set advertising data
AT+BLEADVDATA="0201061409454C45433333303020506C6179657220424C45"
# Start advertising
AT+BLEADVSTART
```

`AT+RST` waits for `ready`; the remaining setup commands wait for `OK`. The STM32
checks the module with `AT` every two seconds.

## GATT

CSV file ref: https://github.com/ckt1031/esp-at/blob/product/v4.2.0.0/components/customized_partitions/raw_data/ble_data/gatts_data.csv

ESP-AT creates its configured GATT table in server mode. Query it with:

```bash
# List services
AT+BLEGATTSSRV?
# List characteristics and properties
AT+BLEGATTSCHAR?
```

The STM32 currently only advertises; it does not read, write, or notify GATT
data. Custom services and characteristics must be added to the ESP-AT build's
`gatts_data.csv` table. After flashing that firmware, query the table for the
service and characteristic indices. Use `AT+BLEGATTSSETATTR` to set a value or
`AT+BLEGATTSNTFY` to notify a connected client; both prompt for the specified
number of raw data bytes.

References: [ESP-AT overview](https://docs.espressif.com/projects/esp-at/en/latest/esp32c6/Get_Started/What_is_ESP-AT.html), [ESP32-C6 BLE AT commands](https://docs.espressif.com/projects/esp-at/en/latest/esp32c6/AT_Command_Set/BLE_AT_Commands.html).
