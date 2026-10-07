#include "esp_ble.h"
#include "esp_at.h"

bool esp_ble_start_advertising(void) {
  /* Server role and GAP name, then connectable advertising on all three
   * channels. Payload: 02 01 06 = BLE flags; 14 09 + 19 ASCII bytes = complete
   * local name. The 24-byte payload fits the 31-byte legacy advertising limit.
   */
  return esp_at_command("AT+BLEINIT=2\r\n") &&
         esp_at_command("AT+BLENAME=\"ELEC3300 Player BLE\"\r\n") &&
         esp_at_command("AT+BLEADVPARAM=50,50,0,0,7,0,,\r\n") &&
         esp_at_command(
             "AT+BLEADVDATA="
             "\"0201061409454C45433333303020506C6179657220424C45\"\r\n") &&
         esp_at_command("AT+BLEADVSTART\r\n");
}
