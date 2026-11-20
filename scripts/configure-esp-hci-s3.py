import argparse
import re
from pathlib import Path


DEFAULT_PROJECT = Path(__file__).resolve().parent.parent / "esp-hci-s3"
TARGET_LINE = 'CONFIG_IDF_TARGET="esp32s3"'
PINS = {
    "GPIO_UART_TXD_OUT": 43,
    "GPIO_UART_RXD_IN": 44,
    "GPIO_UART_RTS_OUT": 6,
    "GPIO_UART_CTS_IN": 7,
}
SETTINGS = {
    "CONFIG_EXAMPLE_HCI_UART_BAUDRATE": "921600",
    "CONFIG_EXAMPLE_HCI_UART_FLOW_CTRL_ENABLE": "y",
    "CONFIG_COMPILER_OPTIMIZATION_PERF": "y",
    "CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_240": "y",
    "CONFIG_ESP_CONSOLE_NONE": "y",
    "CONFIG_ESP_CONSOLE_SECONDARY_NONE": "y",
}
OTHER_CHOICES = (
    "CONFIG_COMPILER_OPTIMIZATION_DEBUG",
    "CONFIG_COMPILER_OPTIMIZATION_SIZE",
    "CONFIG_COMPILER_OPTIMIZATION_NONE",
    "CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_40",
    "CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_80",
    "CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_160",
    "CONFIG_ESP_CONSOLE_UART_DEFAULT",
    "CONFIG_ESP_CONSOLE_USB_CDC",
    "CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG",
    "CONFIG_ESP_CONSOLE_UART_CUSTOM",
    "CONFIG_ESP_CONSOLE_SECONDARY_USB_SERIAL_JTAG",
)


def configure_pins(source: str) -> str:
    for name, pin in PINS.items():
        pattern = rf"^(#define[ \t]+{name}[ \t]+\()[0-9]+(\))"
        source, count = re.subn(pattern, rf"\g<1>{pin}\2", source, flags=re.MULTILINE)
        if count != 1:
            raise ValueError(f"Expected one {name} definition in main/main.c")
    return source


def configure_sdkconfig(config: str) -> str:
    target = re.search(r"^CONFIG_IDF_TARGET=.*$", config, re.MULTILINE)
    if target and target[0] != TARGET_LINE:
        raise ValueError("sdkconfig targets another chip. Use a fresh example copy.")
    if not target:
        config = f"{TARGET_LINE}\n{config}"

    for name in OTHER_CHOICES:
        pattern = rf"^(?:# default:\n)?{name}=y(?:\n|$)"
        config = re.sub(pattern, "", config, flags=re.MULTILINE)

    for name, value in SETTINGS.items():
        line = f"{name}={value}"
        # ESP-IDF 6 marks defaults separately from explicit settings.
        pattern = rf"^(?:# default:\n)?(?:{name}=.*|# {name} is not set)$"
        config, count = re.subn(pattern, line, config, flags=re.MULTILINE)
        if not count:
            separator = "" if config.endswith("\n") else "\n"
            config += f"{separator}{line}\n"
    return config


def main() -> None:
    parser = argparse.ArgumentParser(description="Configure a local ESP32-S3 HCI UART example.")
    parser.add_argument(
        "project", nargs="?", type=Path, default=DEFAULT_PROJECT,
        help="example directory (default: esp-hci-s3 in this repository)",
    )
    project = parser.parse_args().project
    source_path = project / "main" / "main.c"
    config_path = project / "sdkconfig"

    try:
        source = source_path.read_text(encoding="utf-8")
        config = config_path.read_text(encoding="utf-8") if config_path.exists() else ""
        updated_source = configure_pins(source)
        updated_config = configure_sdkconfig(config)
        if updated_source != source:
            source_path.write_text(updated_source, encoding="utf-8")
        if updated_config != config:
            config_path.write_text(updated_config, encoding="utf-8")
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")

    print(f"Configured {project} for ESP32-S3 HCI UART.")


if __name__ == "__main__":
    main()
