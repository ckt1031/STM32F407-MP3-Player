#include "ble/ble_profile.h"

#include "app_util.h"
#include <stddef.h>

/*
 * Ordered GATT database configuration for the ESP32-S3.
 *
 * The ESP32 accepts database changes only before BLE_START. Each tuple is sent
 * as one synchronous command and must receive its matching reply. A failed
 * command aborts the session; a later peer reset rebuilds the whole list.
 */

#define BLE_DEVICE_NAME "ELEC3300 Music 32"

/* Device Information values are hex-encoded UTF-8 because BLE_CHAR_SET accepts
 * bytes, not quoted strings. */
#define BLE_DIS_MANUFACTURER_NAME "454C454333333030" /* ELEC3300 */
#define BLE_DIS_MODEL_NUMBER "4D75736963203332"      /* Music 32 */
/* STM32F407ZGT6 + ESP32-S3 */
#define BLE_DIS_HARDWARE_REVISION                                              \
  "53544D3332463430375A475436202B2045535033322D5333"
/* CubeMX + Arduino ESP32 */
#define BLE_DIS_FIRMWARE_REVISION "437562654D58202B2041726475696E6F204553503332"
#define BLE_DIS_SOFTWARE_REVISION "76302E302E31" /* v0.0.1 */

bool ble_profile_configure(bool (*command)(const char *, const char *)) {
  static const struct {
    const char *command;
    const char *reply;
  } setup[] = {
      /* Device Information service and its read-only values. */
      {"BLE_INIT " BLE_DEVICE_NAME, "OK BLE_INIT"},
      {"BLE_SERVICE_ADD 180A Device Information", "OK BLE_SERVICE_ADD"},
      {"BLE_CHAR_ADD 180A 2A29 READ Manufacturer Name", "OK BLE_CHAR_ADD"},
      {"BLE_CHAR_SET 180A 2A29 " BLE_DIS_MANUFACTURER_NAME, "OK BLE_CHAR_SET"},
      {"BLE_CHAR_ADD 180A 2A24 READ Model Number", "OK BLE_CHAR_ADD"},
      {"BLE_CHAR_SET 180A 2A24 " BLE_DIS_MODEL_NUMBER, "OK BLE_CHAR_SET"},
      {"BLE_CHAR_ADD 180A 2A27 READ Hardware Revision", "OK BLE_CHAR_ADD"},
      {"BLE_CHAR_SET 180A 2A27 " BLE_DIS_HARDWARE_REVISION, "OK BLE_CHAR_SET"},
      {"BLE_CHAR_ADD 180A 2A26 READ Firmware Revision", "OK BLE_CHAR_ADD"},
      {"BLE_CHAR_SET 180A 2A26 " BLE_DIS_FIRMWARE_REVISION, "OK BLE_CHAR_SET"},
      {"BLE_CHAR_ADD 180A 2A28 READ Software Revision", "OK BLE_CHAR_ADD"},
      {"BLE_CHAR_SET 180A 2A28 " BLE_DIS_SOFTWARE_REVISION, "OK BLE_CHAR_SET"},

      /* Player Control service. Initial values are replaced with live state by the link task. */
      {"BLE_SERVICE_ADD " BLE_PLAYER_SERVICE " Player Control",
       "OK BLE_SERVICE_ADD"},
      {"BLE_CHAR_ADD " BLE_PLAYER_SERVICE " " BLE_PLAYER_COMMAND " WRITE Command",
       "OK BLE_CHAR_ADD"},
      {"BLE_CHAR_ADD " BLE_PLAYER_SERVICE " " BLE_PLAYER_STATUS " READ,NOTIFY Status",
       "OK BLE_CHAR_ADD"},
      {"BLE_CHAR_SET " BLE_PLAYER_SERVICE " " BLE_PLAYER_STATUS " 003200000000",
       "OK BLE_CHAR_SET"},
      {"BLE_CHAR_ADD " BLE_PLAYER_SERVICE " " BLE_PLAYER_TRACK " READ Current Track",
       "OK BLE_CHAR_ADD"},
      {"BLE_CHAR_SET " BLE_PLAYER_SERVICE " " BLE_PLAYER_TRACK " 00", "OK BLE_CHAR_SET"},
      {"BLE_CHAR_ADD " BLE_PLAYER_SERVICE " " BLE_PLAYER_TRACK_CHANGED
       " READ,NOTIFY Track Changed",
       "OK BLE_CHAR_ADD"},
      {"BLE_CHAR_SET " BLE_PLAYER_SERVICE " " BLE_PLAYER_TRACK_CHANGED " 01",
       "OK BLE_CHAR_SET"},

      /* Debug LED service used to verify the phone-to-ESP32-to-STM32-to-ESP32 path. */
      {"BLE_SERVICE_ADD " BLE_PROFILE_LED_SERVICE " Debug LED",
       "OK BLE_SERVICE_ADD"},
      {"BLE_CHAR_ADD " BLE_PROFILE_LED_SERVICE " " BLE_PROFILE_LED_CHAR
       " READ,WRITE,NOTIFY LED State",
       "OK BLE_CHAR_ADD"},
      {"BLE_CHAR_SET " BLE_PROFILE_LED_SERVICE " " BLE_PROFILE_LED_CHAR " 00",
       "OK BLE_CHAR_SET"},

      /* Configuration is complete; services and advertising become visible. */
      {"BLE_START", "OK BLE_START"},
  };

  /* Stop at the first mismatch so later setup cannot run against a partially
   * configured database. */
  for (size_t i = 0; i < APP_ARRAY_COUNT(setup); i++) {
    if (!command(setup[i].command, setup[i].reply))
      return false;
  }
  return true;
}
