# SmartStick firmware

Samostalni PlatformIO projekt za razvoj firmwarea na ESP32-WROOM-32. Projekt je odvojen od Node.js izvornog koda u direktoriju `SmartStick-Firmware/`; u Fazi 1 sadrži samo početni firmware i Serial Monitor dijagnostiku. GPS, Wi-Fi, backend, mikrofon i motori nisu implementirani niti se pretpostavlja da su fizički spojeni.

## Faza 1

Faza 1 postavlja PlatformIO okruženje, osnovnu strukturu, logger i neblokirajući statusni ispis. Identitet uređaja, NVS, mrežna komunikacija, GPS simulacija, rute i upravljanje motorima pripadaju kasnijim fazama.

GPIO vrijednosti u `include/pins.h` su `-1`, što znači da pinovi nisu odabrani. Ne spajati periferiju dok se ne potvrde moduli, ožičenje i ograničenja pločice.

## Struktura

Datoteke koje postoje nakon Faze 1:

```text
SmartStick-Firmware/
├── .gitignore
├── platformio.ini
├── README.md
├── include/
│   ├── config.h
│   └── pins.h
└── src/
    ├── main.cpp
    └── utils/
        ├── Logger.cpp
        └── Logger.h
```

Predložena modularna struktura budućih faza:

```text
src/
├── identity/
├── communication/
├── gps/
├── navigation/
├── motors/
├── audio/
├── telemetry/
├── simulation/
├── storage/
└── utils/
```

## Ploča i PlatformIO

Konfiguracija koristi PlatformIO ploču `esp32dev` i Arduino framework. PlatformIO je prepoznaje kao generičku ploču Espressif ESP32 Dev Module (ESP32, 240 MHz, 4 MB flash, 320 KB RAM); to je klasični ESP32 cilj za razvojne pločice s modulom ESP32-WROOM-32, a ne ESP32-S3 ili ESP32-C3.

`platformio.ini` postavlja:

- `platform = espressif32@9.0.0`
- `board = esp32dev`
- `framework = arduino`
- Serial Monitor na 115200 baud

Faza 1 nema vanjskih biblioteka. Koristi samo Arduino framework koji PlatformIO preuzima za odabranu platformu. ArduinoJson, TinyGPSPlus i druge biblioteke dodavat će se tek u fazama koje ih koriste.

## Instalacija i testiranje

U Visual Studio Code instalirati PlatformIO IDE, zatim otvoriti direktorij `SmartStick-Firmware/` kao PlatformIO projekt. PlatformIO Core također se može koristiti iz terminala:

```sh
pio run -e esp32dev
```

Za prijenos na priključenu pločicu:

```sh
pio run -e esp32dev -t upload
```

Za otvaranje Serial Monitora:

```sh
pio device monitor -b 115200
```

Faza 1 provjerava kompajliranje. Prijenos na pločicu nije potreban za izgradnju i treba ga pokušati samo kada je ESP32-WROOM-32 fizički spojen te je odabran ispravan serijski priključak.

Pri pokretanju Serial Monitor prikazuje `SMARTSTICK DEVICE STARTING`, verziju firmwarea i status modula. Svakih pet sekundi ispisuje se status osnovnog firmwarea. Poruke loggera imaju razine `ERROR`, `WARNING`, `INFO` i `DEBUG`; zadana razina je `INFO`, pa se DEBUG poruke ne ispisuju.

## Mrežna arhitektura i Bluetooth

Faza 1 ne uspostavlja mrežnu vezu i ne šalje podatke. Buduća komunikacija s backendom koristit će promjenjivi `BACKEND_URL`; ESP32 se neće povezivati s `localhost` adresom.

Bluetooth Serial/SPP nije isto što i Bluetooth PAN/BNEP i sam po sebi ne daje pristup internetu. Espressifova dokumentacija za ESP-IDF 6.2 opisuje PAN/BNEP API za ESP32, no to još ne potvrđuje da je taj API dostupan kroz odabranu PlatformIO Arduino platformu ni da ga podržava ciljani telefon. PAN se zato ne predstavlja kao implementiran. U kasnijoj fazi provjerit će se konkretna verzija frameworka i kompatibilnost telefona; Wi-Fi hotspot telefona ostaje predviđena zamjenska veza.

## Izvori kompatibilnosti

- [PlatformIO: Espressif ESP32 Dev Module](https://docs.piolabs.com/hardware/boards/espressif32/esp32dev)
- [PlatformIO: Espressif 32 platforma](https://docs.platformio.org/en/latest/platforms/espressif32.html)
- [Espressif ESP-IDF: Bluetooth PAN API za ESP32](https://docs.espressif.com/projects/esp-idf/en/release-v6.2/esp32/api-reference/bluetooth/esp_pan.html)
