# SmartStick firmware

Samostalni PlatformIO projekt za razvoj firmwarea na ESP32-WROOM-32. Projekt je odvojen od Node.js izvornog koda u direktoriju `SmartStick-Firmware/`. GPS, mikrofon i motori još nisu implementirani niti se pretpostavlja da su fizički spojeni.

## Faza 1

Faza 1 postavlja PlatformIO okruženje, osnovnu strukturu, logger i neblokirajući statusni ispis.

## Faza 2 – identitet uređaja

`DeviceIdentity` generira `deviceId` i `serialNumber` pri prvom pokretanju te ih sprema zajedno u jedan NVS string zapis. Oba imaju točno 32 velika heksadecimalna znaka, počinju s tvorničkim Wi-Fi MAC prefiksom ESP32-WROOM-32, imaju slučajni sufiks i međusobno su različita. MAC prefiks osigurava jedinstvenost među pločicama čak i kada Wi-Fi i Bluetooth nisu uključeni; identifikatori nisu autentifikacijski tokeni.

Pri pokretanju se spremljeni zapis i oba identifikatora validiraju. Ako su neispravni, uređaj generira i sprema novi par. Pri normalnom ponovnom pokretanju učitava se isti par. Identifikatori se ispisuju u Serial Monitoru; token za backend konfigurira se zasebno i nikad se ne ispisuje.

`resetForService()` je zasebna servisna metoda i ne poziva se pri pokretanju niti postoji naredba za resetiranje u Serial Monitoru. Firmware još nema servisnu autentikaciju; budući servisni postupak mora provjeriti administratorsko odobrenje prije poziva ove metode.

Host test koristi lažnu NVS pohranu za provjeru formata, različitosti, ponovnog učitavanja nakon rekonstrukcije objekta, oporavka od oštećenog zapisa i pogreške pri spremanju. To nije fizički test prekida napajanja; stvarno NVS testiranje na pločici još nije provedeno.

## Faza 3 – mrežna komunikacija

`NetworkManager` koristi Wi-Fi postaju (STA) te neblokirajuće pokušava primarnu mrežu, a nakon isteka veze i hotspot alternativu. PAN/BNEP nije implementiran: u korištenoj PlatformIO Arduino ESP32 distribuciji postoji Bluetooth Classic/SPP API, ali nije dostupan `esp_pan` API potreban za IP PAN. U ovoj fazi podržani put je Wi-Fi; mobilni hotspot može biti primarni ili rezervni profil.

`BackendClient` provjerava lokalni poslužitelj svakih 30 sekundi putem `GET /api/device/status`. Uspjeh zahtijeva HTTP 200 i valjan Bearer token uređaja; poslužitelj provjerava da je uređaj aktivan i pridružen aktivnoj osobi. Klijent odbija adrese izvan privatnih IPv4 raspona i ne slijedi HTTP preusmjeravanja. Telemetrija još nije slana.

Vjerodajnice se ne spremaju u Git. Kopirati `include/secrets.example.h` u ignoriranu datoteku `include/secrets.h` i upisati:

- primarni Wi-Fi SSID i lozinku;
- po želji SSID i lozinku mobilnog hotspota kao zamjensku mrežu;
- privatnu IPv4 adresu računala na kojem radi backend, port (zadano `3000`) i token uređaja.

Poslužitelj mora biti dostupan uređaju preko lokalne mreže i slušati na toj adresi; za Node.js poslužitelj postaviti `HOST=0.0.0.0` i odgovarajući `PORT`, uz vatrozid koji ograničava pristup na pouzdanu lokalnu mrežu. `localhost` se ne koristi jer bi označavao sam ESP32. U administratorskom sučelju registrirati uređaj s `deviceId` i `serialNumber` ispisanima pri pokretanju, pridružiti ga aktivnoj osobi i sigurno spremiti jednokratno prikazani token u `secrets.h`. Token se nikad ne ispisuje na Serial Monitor.

Ova razvojna veza koristi HTTP na privatnoj LAN adresi, pa Bearer token nije šifriran na aplikacijskom sloju. Koristiti samo na pouzdanoj lokalnoj mreži; ne povezivati preko javnog Wi-Fi-ja. Produkcijski TLS ostaje nužan. USB-serijski adapter je pronađen, ali firmware nije prenesen niti je provjeren stvarni backend spoj; pristupne vjerodajnice i lokalnu IP adresu treba unijeti u lokalnu `secrets.h` datoteku.

GPIO vrijednosti u `include/pins.h` su `-1`, što znači da pinovi nisu odabrani. Ne spajati periferiju dok se ne potvrde moduli, ožičenje i ograničenja pločice.

## Struktura

Struktura trenutačne verzije:

```text
SmartStick-Firmware/
├── .gitignore
├── platformio.ini
├── README.md
├── include/
│   ├── network/
│   │   └── PrivateIpv4.h
│   ├── config.h
│   ├── pins.h
│   └── secrets.example.h
└── src/
    ├── identity/
    │   ├── DeviceIdentity.cpp
    │   └── DeviceIdentity.h
    ├── network/
    │   ├── BackendClient.cpp
    │   ├── BackendClient.h
    │   ├── NetworkManager.cpp
    │   └── NetworkManager.h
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

Host test identiteta nalazi se u `test/host/`, a lažne ESP32/NVS API-je koristi samo testni build.

## Ploča i PlatformIO

Konfiguracija koristi PlatformIO ploču `esp32dev` i Arduino framework. PlatformIO je prepoznaje kao generičku ploču Espressif ESP32 Dev Module (ESP32, 240 MHz, 4 MB flash, 320 KB RAM); to je klasični ESP32 cilj za razvojne pločice s modulom ESP32-WROOM-32, a ne ESP32-S3 ili ESP32-C3.

`platformio.ini` postavlja:

- `platform = espressif32@9.0.0`
- `board = esp32dev`
- `framework = arduino`
- Serial Monitor na 115200 baud

Firmware ne dodaje vanjske biblioteke. Faza 2 koristi ugrađene Arduino-ESP32 `Preferences` (NVS), `esp_read_mac` i `esp_fill_random`. Faza 3 koristi ugrađene `WiFi` i `HTTPClient`.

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

`pio run -e esp32dev` provjerava kompajliranje firmwarea. Prijenos na pločicu nije potreban za izgradnju i treba ga pokušati samo kada je ESP32-WROOM-32 fizički spojen te je odabran ispravan serijski priključak.

Host testovi pokreću se iz direktorija `SmartStick-Firmware/`. Test identiteta:

```sh
c++ -std=c++11 -Wall -Wextra -Werror \
  -I test/host/stubs -I src/identity \
  src/identity/DeviceIdentity.cpp test/host/test_device_identity.cpp \
  -o /tmp/smartstick_device_identity_test
/tmp/smartstick_device_identity_test
```

Test privatnih adresa poslužitelja:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -I include \
  test/host/test_private_ipv4.cpp -o /tmp/smartstick_private_ipv4_test
/tmp/smartstick_private_ipv4_test
```

Kompajliranje firmwarea i host testiranje ne zamjenjuju provjeru stvarnog NVS-a nakon prekida napajanja. Za to je potrebno spojiti ESP32 i usporediti oba ispisana identifikatora prije i nakon ponovnog pokretanja.

Pri pokretanju Serial Monitor prikazuje poruku o pokretanju, verziju firmwarea, ID-jeve i status mreže na hrvatskom jeziku. Svakih pet sekundi ispisuje se stanje Wi-Fi veze i lokalnog poslužitelja. Poruke loggera imaju razine `GREŠKA`, `UPOZORENJE`, `INFO` i `OTKLANJANJE_POGREŠAKA`; zadana razina je `INFO`, pa se poruke za otklanjanje pogrešaka ne ispisuju.

## Mrežna arhitektura i Bluetooth

Bluetooth Serial/SPP nije isto što i Bluetooth PAN/BNEP i sam po sebi ne daje pristup internetu. Za ovu verziju PlatformIO/Arduino PAN API nije dostupan; ESP-IDF dokumentacija opisuje PAN za novije ESP-IDF verzije, ali se ne može koristiti bez promjene ciljnog okruženja.

## Izvori kompatibilnosti

- [PlatformIO: Espressif ESP32 Dev Module](https://docs.piolabs.com/hardware/boards/espressif32/esp32dev)
- [PlatformIO: Espressif 32 platforma](https://docs.platformio.org/en/latest/platforms/espressif32.html)
- [Espressif ESP-IDF: Bluetooth PAN API za ESP32](https://docs.espressif.com/projects/esp-idf/en/release-v6.2/esp32/api-reference/bluetooth/esp_pan.html)
- [Arduino-ESP32: Preferences i NVS](https://docs.espressif.com/projects/arduino-esp32/en/latest/api/preferences.html)
