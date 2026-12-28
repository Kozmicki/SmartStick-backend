# SmartStick firmware

Samostalni PlatformIO projekt za razvoj firmwarea na ESP32-WROOM-32. Projekt je odvojen od Node.js izvornog koda u direktoriju `SmartStick-Firmware/`. GPS simulator je implementiran; mikrofon i fizički vibro motori nisu spojeni. Motori su prema zadanim postavkama simulirani.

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

## Faza 4 – GPS simulacija i telemetrija

`GPSManager` upravlja izvorom lokacije, a `GPSSimulator` generira sintetičke točke duž ravne geodetske linije od autobusnog kolodvora u Pločama do ranije korištene demo koordinate u Ulici Vladimira Nazora 43. Simulacija počinje tek nakon uspješne provjere uređaja na backendu, šalje početnu točku odmah te zatim napreduje 15 metara svake sekunde. Točnost simulacije je 5 metara. Ovo nije cestovna navigacijska ruta i ne koristi fizički GPS prijamnik.

Svaka točka šalje se na `POST /api/device/telemetry` s `location.source: "simulation"`. Backend sprema takve zapise s `simulationKind: "firmware_gps"` i objavljuje ih kao simulirane lokacije, ali ne pokreće navigacijske obavijesti o polasku ili dolasku. Time su sintetičke koordinate odvojene od stvarne lokacije uređaja i od aplikacijskih simulacija.

Host GPS test provjerava početnu i završnu koordinatu, razmak između koraka, brzinu, oznaku izvora, vremenski interval i odbijanje nevaljanih konfiguracija. Pokrenuti iz direktorija `SmartStick-Firmware/`:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -I include -I src \
  src/gps/GPSSimulator.cpp test/host/test_gps_simulator.cpp \
  -o /tmp/smartstick_gps_simulator_test
/tmp/smartstick_gps_simulator_test
```

Za integracijsku provjeru backend telemetrije postaviti `TEST_MONGODB_URI` na zasebnu lokalnu MongoDB instancu i pokrenuti `node --test tests/realtime.integration.test.js` iz korijena repozitorija. Bez te varijable integracijski test se preskače; zasebni `node --test tests/device-telemetry.test.js` provjerava validaciju i označavanje izvora bez baze podataka. Fizički GPS prijamnik, prijenos firmwarea na pločicu i stvarni uređajski test telemetrije nisu obuhvaćeni ovom fazom.

## Faza 5 – navigacijska ruta s backendom

Backend izračunava i validira rutu te sprema je kao dio navigacijske sesije u MongoDB-u. Uređaj ovlašten svojim tokenom može dohvatiti najnoviju neisteklu planiranu rutu za dodijeljenu osobu putem `GET /api/device/navigation/active`; odgovor sadrži identifikator sesije, polazište, odredište i provjerenu geometriju rute, a `session: null` znači da trenutačno nema aktivne rute. Geometrija se ne zapisuje u trajnu pohranu ESP32; tijekom Faze 6 uređaj drži ograničenu kopiju samo u RAM-u, dok backend ostaje izvor trajno pohranjene sesije i rute.

## Faza 6 – navigacija i odstupanje

`BackendClient` svakih 30 sekundi dohvaća aktivnu sesiju, a `RouteManager` prihvaća samo valjanu sesiju i najviše 512 točaka te rutu drži privremeno u RAM-u. Backend sažima geometriju rute za uređaj uz najveće odstupanje 20 metara; ako rutu nije moguće sigurno svesti na ograničenje, zahtjev se odbija umjesto da se tiho odrežu točke. `DeviationDetector` računa najkraću udaljenost do segmenata rute i stranu odstupanja gledano u smjeru kretanja. Mrtva zona iznosi najmanje 5 metara, odnosno više ako je GPS prijavio veću neizvjesnost. `GpsFilter` koristi eksponencijalno zaglađivanje s faktorom 0,35 i odbacuje nevaljane točke te točke s točnošću lošijom od 100 metara.

Backend testovi rute i aktivne sesije pokreću se iz korijena repozitorija naredbom `TEST_MONGODB_URI=mongodb://127.0.0.1:27017 node --test tests/navigation.integration.test.js`; geometrija rute ima i testove koji ne trebaju bazu.

Host testovi navigacije pokreću se iz direktorija `SmartStick-Firmware/`:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -I include -I src \
  src/gps/GpsFilter.cpp src/navigation/RouteManager.cpp \
  src/navigation/DeviationDetector.cpp test/host/test_navigation.cpp \
  -o /tmp/smartstick_navigation_test
/tmp/smartstick_navigation_test
```

## Struktura

Struktura trenutačne verzije:

```text
SmartStick-Firmware/
├── .gitignore
├── platformio.ini
├── README.md
├── include/
│   ├── gps/
│   │   └── GpsFix.h
│   ├── network/
│   │   └── PrivateIpv4.h
│   ├── config.h
│   ├── pins.h
│   └── secrets.example.h
├── src/
    ├── audio/
    │   ├── MicrophoneManager.cpp
    │   └── MicrophoneManager.h
    ├── identity/
    │   ├── DeviceIdentity.cpp
    │   └── DeviceIdentity.h
    ├── gps/
    │   ├── GpsFilter.cpp
    │   ├── GpsFilter.h
    │   ├── GPSManager.cpp
    │   ├── GPSManager.h
    │   ├── GPSSimulator.cpp
    │   └── GPSSimulator.h
    ├── navigation/
    │   ├── DeviationDetector.cpp
    │   ├── DeviationDetector.h
    │   ├── RouteManager.cpp
    │   └── RouteManager.h
    ├── motors/
    │   ├── MotorOutput.cpp
    │   ├── MotorOutput.h
    │   ├── PwmMotorOutput.cpp
    │   ├── VibrationManager.cpp
    │   └── VibrationManager.h
    ├── network/
    │   ├── BackendClient.cpp
    │   ├── BackendClient.h
    │   ├── NetworkManager.cpp
    │   └── NetworkManager.h
    ├── main.cpp
    ├── utils/
        ├── Logger.cpp
        └── Logger.h
└── test/
│   └── host/
│       ├── test_device_identity.cpp
│       ├── test_gps_simulator.cpp
│       ├── test_microphone.cpp
│       ├── test_navigation.cpp
│       ├── test_private_ipv4.cpp
│       └── test_vibration.cpp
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

`lib_deps` dodaje ArduinoJson 7.4.2 za parsiranje ograničenog odgovora aktivne rute. Faza 2 koristi ugrađene Arduino-ESP32 `Preferences` (NVS), `esp_read_mac` i `esp_fill_random`; Faze 3–5 koriste ugrađene `WiFi` i `HTTPClient`.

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

Host test GPS simulacije nalazi se u `test/host/test_gps_simulator.cpp`; njegova naredba nalazi se u odjeljku Faza 4.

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

## Faza 7 – vibro motori

`VibrationManager` pretvara odstupanje izvan mrtve zone u neblokirajuće vibracijske impulse: odstupanje ulijevo aktivira lijevi motor, a odstupanje udesno desni motor. Nepoznato odstupanje i lokacija unutar mrtve zone zaustavljaju oba motora. Impuls traje 250 ms u ciklusu od 600 ms, a simulirana snaga je 180/255.

Zadani način rada je simulacija (`SMARTSTICK_VIBRATION_SIMULATION 1`); Serial Monitor ispisuje promjene stanja lijevog i desnog motora bez upravljanja GPIO-ima. PWM koristi LEDC na 200 Hz i 8-bitnu razlučivost, ali se ne aktivira dok simulacija nije isključena i dva sigurna, različita GPIO pina nisu zadana u lokalnom `include/secrets.h`. Pwm izlaz odbija nedodijeljene, iste ili rezervirane pinove. Motore ne spajati izravno na ESP32 GPIO: koristiti odgovarajući tranzistorski/driver sklop i vanjsko napajanje prema specifikaciji motora. Fizičko ožičenje još nije potvrđeno ni testirano.

Host test provjerava lijevi i desni motor, pulsiranje, zaustavljanje u mrtvoj zoni i odbijanje neispravnog pokretanja:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -I include -I src \
  src/motors/VibrationManager.cpp test/host/test_vibration.cpp \
  -o /tmp/smartstick_vibration_test
/tmp/smartstick_vibration_test
```

## Faza 8 – mikrofon i glasovne naredbe

`MicrophoneManager` zasad simulira jednokratni mono WAV zapis tišine (PCM, 16 kHz, 16-bit) jer model i ožičenje fizičkog mikrofona nisu potvrđeni. Nakon prve uspješne veze s backendom firmware jednom šalje taj zapis u pozadinskom FreeRTOS zadatku, bez blokiranja navigacijske petlje. Ovo provjerava prijenos i obradu audio formata, ali tišina nije govor i sama ne može pokrenuti rutu.

Ovlašteni uređaj šalje WAV na `POST /api/device/voice-command`. Backend koristi postojeći Whisper.cpp servis; prepoznate naredbe poput „Odvedi me do …”, „Želim ići do …” i „Postavi odredište na …” daju tekst odredišta. Ruta se stvara automatski samo uz točno jedan geokodirani rezultat, valjanu pješačku rutu i lokaciju tog uređaja staru najviše pet minuta. Kod neprepoznate naredbe, više kandidata, nedostupnih servisa ili zastarjele lokacije ruta se ne stvara. Uređajem pokrenute sesije nemaju pojedinačnog vlasnika i vidljive su samo korisnicima koji za osobu imaju ovlast `navigation:read`; obavijesti o polasku i dolasku šalju se samo korisnicima s pripadajućim ovlastima.

Whisper.cpp ostaje isključen po zadanim postavkama. Za stvarno prepoznavanje govora backend mora imati FFmpeg i Whisper.cpp te konfiguriran model (`WHISPER_ENABLED=true`, `WHISPER_MODEL_PATH=...`). Audio i transkript ne spremaju se u bazu; backend koristi privremeni WAV koji briše nakon obrade. HTTP prijenos u sadašnjoj LAN konfiguraciji nije šifriran, zato uređaj povezivati samo na pouzdanu lokalnu mrežu. Fizički mikrofon, stvarni hrvatski govorni uzorak i produkcijski Whisper model nisu testirani.

Host test firmware simulacije pokrenite iz direktorija `SmartStick-Firmware/`, a Node.js testove iz korijena repozitorija:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -I include -I src \
  src/audio/MicrophoneManager.cpp test/host/test_microphone.cpp \
  -o /tmp/smartstick_microphone_test
/tmp/smartstick_microphone_test
```

```sh
node --test tests/device-voice.test.js tests/whisper.test.js
TEST_MONGODB_URI=mongodb://127.0.0.1:27017 node --test tests/navigation.integration.test.js
```

## Mrežna arhitektura i Bluetooth

Bluetooth Serial/SPP nije isto što i Bluetooth PAN/BNEP i sam po sebi ne daje pristup internetu. Za ovu verziju PlatformIO/Arduino PAN API nije dostupan; ESP-IDF dokumentacija opisuje PAN za novije ESP-IDF verzije, ali se ne može koristiti bez promjene ciljnog okruženja.

## Izvori kompatibilnosti

- [PlatformIO: Espressif ESP32 Dev Module](https://docs.piolabs.com/hardware/boards/espressif32/esp32dev)
- [PlatformIO: Espressif 32 platforma](https://docs.platformio.org/en/latest/platforms/espressif32.html)
- [Espressif ESP-IDF: Bluetooth PAN API za ESP32](https://docs.espressif.com/projects/esp-idf/en/release-v6.2/esp32/api-reference/bluetooth/esp_pan.html)
- [Arduino-ESP32: Preferences i NVS](https://docs.espressif.com/projects/arduino-esp32/en/latest/api/preferences.html)
