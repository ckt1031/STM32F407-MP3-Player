# Host regression tests

Run from the repository root with PlatformIO and a host C++17 compiler (GCC or
Clang) with AddressSanitizer and UndefinedBehaviorSanitizer support:

```sh
pio test --project-dir ESP32-S3 -e native -e native-bluedroid
```

Both environments compile the production `commands.cpp`, `ble.cpp`, and `led.cpp`.
`native` exercises the NimBLE conditional path; `native-bluedroid` exercises
explicit permissions and CCCD creation. Unity runs assertions; the doubles in
`support/` record UART/RGB/BLE calls and allow failures to be injected. They do
not implement a Bluetooth stack or prove compatibility with either real stack.

Coverage includes command replies and malformed arguments, system status and boot
identity, UUID/property validation, database limits and locking, binary SET values
and preservation on invalid input, notification preconditions/limits, connection
and phone-write event framing, and initialization/creation/start/advertising
failures and supported retries.

Each `test_*` directory runs as a separate executable. Boot/startup scenarios
therefore get fresh private firmware state without adding production reset hooks.
Value/event suites share a fixed database within their executable and restore
values, connection counts, counters, and output captures before each test.

To run a single suite:

```sh
pio test --project-dir ESP32-S3 -e native -f test_values
```

The board remains the default build environment:

```sh
pio run --project-dir ESP32-S3
```

`main.cpp` UART reception, real allocation behavior, BLE delivery/subscriptions,
concurrent UART writes, radio behavior, timing, and electrical integration need
hardware checks. Verify advertising, phone writes, notifications, disconnect and
restart, and STM32 UART replies/events on the actual devices.
