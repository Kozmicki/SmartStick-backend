# SmartStick firmware

Samostalni PlatformIO/ESP-IDF projekt za firmware ESP32-WROOM-32, odvojen od Node.js izvornog koda. Firmware se gradi s ESP-IDF commitom `6b6da3bcfd20af7c58b3285aa05753072ff02615`, koji uključuje PAN/BNEP API. GPS i mikrofon su simulirani; fizički vibro motori nisu spojeni, pa su motori zadano simulirani.

## Faza 1

Faza 1 postavlja PlatformIO okruženje, osnovnu strukturu, logger i neblokirajući statusni ispis.

## Faza 2 – identitet uređaja

`DeviceIdentity` generira `deviceId` i `serialNumber` pri prvom pokretanju te ih sprema zajedno u jedan NVS string zapis. Oba imaju točno 32 velika heksadecimalna znaka, počinju s tvorničkim Wi-Fi MAC prefiksom ESP32-WROOM-32, imaju slučajni sufiks i međusobno su različita. MAC prefiks osigurava jedinstvenost među pločicama čak i kada Wi-Fi i Bluetooth nisu uključeni; identifikatori nisu autentifikacijski tokeni. Vlastita particijska tablica zadržava NVS i OTA podatkovne particije na dosadašnjim pomacima; firmware pri nekompatibilnom NVS-u prekida pokretanje umjesto automatskog brisanja spremljenog identiteta.

Pri pokretanju se spremljeni zapis i oba identifikatora validiraju. Ako su neispravni, uređaj generira i sprema novi par. Pri normalnom ponovnom pokretanju učitava se isti par. Identifikatori se ispisuju u Serial Monitoru; token za backend konfigurira se zasebno i nikad se ne ispisuje.

`resetForService()` je zasebna servisna metoda i ne poziva se pri pokretanju niti postoji naredba za resetiranje u Serial Monitoru. Firmware još nema servisnu autentikaciju; budući servisni postupak mora provjeriti administratorsko odobrenje prije poziva ove metode.

Host test koristi lažnu NVS pohranu za provjeru formata, različitosti, ponovnog učitavanja nakon rekonstrukcije objekta, oporavka od oštećenog zapisa i pogreške pri spremanju. To nije fizički test prekida napajanja; stvarno NVS testiranje na pločici još nije provedeno.

## Faza 3 – mrežna komunikacija

`NetworkManager` može koristiti Wi-Fi postaju (STA) ili Bluetooth PANU klijent. Ako je konfiguriran `SMARTSTICK_PAN_TARGET_NAME`, SmartStick traži Bluetooth uređaj čiji se puni naziv točno podudara i pokušava se spojiti na njega kao PANU klijent. Uspješno uparenu adresu sprema uz naziv u NVS za ponovno povezivanje. Naziv se može postaviti u `include/secrets.h`; lokalna ignorirana datoteka `include/pan_target.local.h` može ga nadjačati. Nakon promjene naziva potreban je novi build i upload. Ako naziv nije zadan, uređaj čeka uparivanje koje je pokrenuo mobitel i pamti posljednji upareni uređaj. Vidljivost SmartSticka u Bluetooth postavkama iPhonea nije zajamčena.

Za iPhone uključiti Osobni hotspot i opciju dopuštanja drugim korisnicima, uključiti Bluetooth te tijekom traženja i uparivanja ostati na zaslonu Bluetooth postavki. Potvrditi zahtjev za uparivanje ako se pojavi. PAN povezivanje, dodjela IP adrese i ponovno povezivanje provjereni su s jednim iPhoneom; pristup internetu nije provjeren. Uparivanje samo po sebi ne jamči tethering. PAN koristi DHCP preko BNEP-a; Wi-Fi profili ostaju rezervna veza. Bluetooth naziv i Wi-Fi STA hostname dobivaju `SmartStick` uz prvih šest znakova serijskog broja. Wi-Fi hostname nije SSID pristupne točke.

PlatformIO je konfiguriran na fiksni ESP-IDF commit `6b6da3bcfd20af7c58b3285aa05753072ff02615`; za ručnu instalaciju ESP-IDF-a preuzeti taj commit, pokrenuti `install.sh esp32`, zatim `export.sh`. Build i upload naredbe iz direktorija firmwarea su `pio run` i `pio run -t upload`.

`BackendClient` provjerava lokalni poslužitelj svakih 30 sekundi putem `GET /api/device/status`. Uspjeh zahtijeva HTTP 200 i valjan Bearer token uređaja; poslužitelj provjerava da je uređaj aktivan i pridružen aktivnoj osobi. Klijent odbija adrese izvan privatnih IPv4 raspona i ne slijedi HTTP preusmjeravanja. HTTP zahtjevi koriste ESP-IDF klijent, a JSON odgovori parsiraju se preko upravljane komponente `espressif/cjson`.

Vjerodajnice se ne spremaju u Git. Kopirati `include/secrets.example.h` u ignoriranu datoteku `include/secrets.h` i upisati:

- primarni Wi-Fi SSID i lozinku;
- po želji SSID i lozinku mobilnog hotspota kao zamjensku mrežu;
- za PAN internet po želji postaviti točan Bluetooth naziv mobitela i uključiti njegov hotspot ili Bluetooth tethering;
- privatnu IPv4 adresu računala na kojem radi backend, port (zadano `3000`) i token uređaja.

Poslužitelj mora biti dostupan uređaju preko lokalne mreže i slušati na toj adresi; za Node.js poslužitelj postaviti `HOST=0.0.0.0` i odgovarajući `PORT`, uz vatrozid koji ograničava pristup na pouzdanu lokalnu mrežu. `localhost` se ne koristi jer bi označavao sam ESP32. U administratorskom sučelju registrirati uređaj s `deviceId` i `serialNumber` ispisanima pri pokretanju, pridružiti ga aktivnoj osobi i sigurno spremiti jednokratno prikazani token u `secrets.h`. Token se nikad ne ispisuje na Serial Monitor.

Ova razvojna veza koristi HTTP na privatnoj LAN adresi, pa Bearer token nije šifriran na aplikacijskom sloju. Koristiti samo na pouzdanoj lokalnoj mreži; ne povezivati preko javnog Wi-Fi-ja. Produkcijski TLS ostaje nužan. Za PAN internet odabrani mobitel mora imati uključen Bluetooth tethering.

GPIO vrijednosti u `include/pins.h` su `-1`, što znači da pinovi nisu odabrani. Ne spajati periferiju dok se ne potvrde moduli, ožičenje i ograničenja pločice.

## Faza 4 – GPS simulacija i telemetrija

`GPSManager` upravlja izvorom lokacije. Nakon uspješne provjere backenda `GPSSimulator` čeka aktivnu pješačku rutu i slijedi njezine točke, uključujući skretanja, ciljnom brzinom 15 m/s. Bez aktivne rute ostaje na autobusnom kolodvoru u Pločama ili posljednjoj simuliranoj lokaciji; nakon završetka ostaje na zadnjoj točki rute, koja ne mora biti adresa. Dok miruje, lokaciju ponavlja svakih 30 sekundi. Simulirana točnost je 5 metara; uređaj ne koristi fizički GPS prijamnik. Kvaliteta trase ovisi o dostupnoj karti i navigacijskom servisu i nije fizički potvrđena.

Svaka točka šalje se na `POST /api/device/telemetry` s `location.source: "simulation"`. Backend sprema takve zapise s `simulationKind: "firmware_gps"` i objavljuje ih kao simulirane lokacije. Na početku i na kraju aktivne rute šalje obavijesti označene kao simulacija, a sesiju završava na zadnjoj točki izračunate rute. Kraj rute može se razlikovati od odabrane adrese; ravni spoj do adrese ne dodaje se i dolazak do samog ulaza nije potvrđen.

Host GPS test provjerava praćenje skretanja, promjenu rute, zaustavljanje na zadnjoj točki rute, brzinu i odbijanje nevaljanih konfiguracija. Pokrenuti iz direktorija `SmartStick-Firmware/`:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -I include -I src \
  src/gps/GPSSimulator.cpp src/navigation/RouteManager.cpp \
  test/host/test_gps_simulator.cpp \
  -o /tmp/smartstick_gps_simulator_test
/tmp/smartstick_gps_simulator_test
```

Za integracijsku provjeru backend telemetrije postaviti `TEST_MONGODB_URI` na zasebnu lokalnu MongoDB instancu i pokrenuti `node --test tests/realtime.integration.test.js` iz korijena repozitorija. Bez te varijable integracijski test se preskače; zasebni `node --test tests/device-telemetry.test.js` provjerava validaciju i označavanje izvora bez baze podataka. Fizički GPS prijamnik, prijenos firmwarea na pločicu i stvarni uređajski test telemetrije nisu obuhvaćeni ovom fazom.

## Faza 5 – navigacijska ruta s backendom

Backend izračunava i validira rutu te sprema je kao dio navigacijske sesije u MongoDB-u. Uređaj ovlašten svojim tokenom može dohvatiti najnoviju neisteklu planiranu rutu za dodijeljenu osobu putem `GET /api/device/navigation/active`; odgovor sadrži identifikator sesije, polazište, odredište i strukturno provjerenu geometriju rute, a `session: null` znači da trenutačno nema aktivne rute. Backend ne dodaje ravni spoj do adrese. Geometrija se ne zapisuje u trajnu pohranu ESP32; tijekom Faze 6 uređaj drži ograničenu kopiju samo u RAM-u, dok backend ostaje izvor trajno pohranjene sesije i rute.

Nakon primitka dijela klijent smanjuje međuspremnik odgovora na stvarnu veličinu prije obrade JSON-a, čime oslobađa memoriju za parser. Ako memorije i dalje nema dovoljno, dohvat može biti neuspješan; aktivna ruta može ostati u RAM-u i nije potvrđena kao svježa. Dostupnost memorije ovisi o opterećenju uređaja.

Ako neuspjela provjera ili gubitak veze ostave rutu u RAM-u, firmware jednom ispisuje upozorenje u serijski dnevnik i nastavlja postojeću simulaciju gdje je to moguće. Nakon uspješne ponovne provjere ispisuje potvrdu. Bez veze s backendom navigacijske vibracije ostaju isključene; na kraju dijela simulator čeka sljedeći dio. Nevaljan odgovor koji odbacuje rutu ili potvrđena promjena sesije i dalje brišu prethodnu rutu. Ovo upozorenje nije obavijest na telefonu, ne dokazuje svježinu između provjera i ne čini navigaciju sigurnom.

## Faza 6 – navigacija i odstupanje

`BackendClient` svakih 30 sekundi provjerava aktivnu sesiju, a `RouteManager` u RAM-u drži najviše 512 točaka trenutačnog dijela. Backend prenosi izvornu geometriju bez pojednostavljenja u dijelovima s jednom zajedničkom točkom, za rute do 25 000 točaka. Simulator na kraju dijela čeka slanje lokacije i dohvat sljedećeg; neuspjeli dohvat ponavlja se, a promjena sesije pokreće dohvat od početka. Telemetrija označava sesiju i završni dio kako međudijelovi ne bi završili rutu.

Stariji firmware bez podrške za dijelove dobiva HTTP 422 za rute s više od 512 točaka i može zadržati staru rutu nakon pogreške; ažurirati firmware i provjeriti aktivnu rutu. Prelazak između dijelova namijenjen je simuliranom GPS-u i nije ispitan na fizičkom ESP32-u niti implementiran za stvarni GPS.

`DeviationDetector` računa najkraću udaljenost do segmenata trenutačnog dijela i stranu odstupanja gledano u smjeru rute. Mrtva zona iznosi najmanje 5 metara, odnosno više ako je GPS prijavio veću neizvjesnost. `GpsFilter` koristi eksponencijalno zaglađivanje s faktorom 0,35 i odbacuje nevaljane točke te točke s točnošću lošijom od 100 metara. Odbijena točka, pogreška izračuna ili promjena rute poništavaju prethodno navigacijsko odstupanje i filtar; nova smjernica zahtijeva valjano očitanje. Glasovne potvrde su zasebne od navigacijskih vibracija.

Zaseban FreeRTOS zadatak upravlja vibracijama i poništava navigacijski smjer ako od valjanog simuliranog GPS očitanja prođu tri sekunde (tri uobičajena intervala simulacije). Novo valjano očitanje može ponovno pokrenuti upozorenje; nakon prekida filtar se ponovno pokreće. Pri mirovanju simulator može slati svakih 30 sekundi, pa upozorenje u međuvremenu istekne. Glasovne potvrde i dalje mogu vibrirati neovisno o navigaciji.

Istek je eksperimentalna zaštita za simulaciju, a ne potvrđeni prag za fizički GPS. Zaseban zadatak mora dobivati procesorsko vrijeme i izlaz mora ispravno raditi; blokada zadatka, raspoređivanje, prekidi i stvarno zaustavljanje motora nisu ispitani na ESP32-u. Uređaj nije sigurno navigacijsko pomagalo.

Backend testovi rute i aktivne sesije pokreću se iz korijena repozitorija naredbom `TEST_MONGODB_URI=mongodb://127.0.0.1:27017 node --test tests/navigation.integration.test.js`; geometrija rute ima i testove koji ne trebaju bazu.

Host testovi navigacije pokreću se iz direktorija `SmartStick-Firmware/`:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -I include -I src \
  src/gps/GpsFilter.cpp src/navigation/RouteManager.cpp src/motors/VibrationManager.cpp \
  src/navigation/DeviationDetector.cpp test/host/test_navigation.cpp \
  -o /tmp/smartstick_navigation_test
/tmp/smartstick_navigation_test
```

## Struktura

Struktura trenutačne verzije:

```text
SmartStick-Firmware/
├── .gitignore
├── CMakeLists.txt
├── dependencies.lock
├── main/
│   ├── CMakeLists.txt
│   └── idf_component.yml
├── platformio.ini
├── partitions.csv
├── README.md
├── sdkconfig.defaults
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
    │   ├── BluetoothPanManager.cpp
    │   ├── BluetoothPanManager.h
    │   ├── NetworkManager.cpp
    │   ├── NetworkManager.h
    │   ├── PanNetif.cpp
    │   └── PanNetif.h
    ├── platform/
    │   ├── Preferences.cpp
    │   └── Preferences.h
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

Konfiguracija koristi PlatformIO ploču `esp32dev` i ESP-IDF framework. PlatformIO je prepoznaje kao generičku ploču Espressif ESP32 Dev Module (ESP32, 240 MHz, 4 MB flash, 320 KB RAM); to je klasični ESP32 cilj za razvojne pločice s modulom ESP32-WROOM-32, a ne ESP32-S3 ili ESP32-C3.

`platformio.ini` postavlja:

- `platform = espressif32@9.0.0`
- `board = esp32dev`
- `framework = espidf`
- `platform_packages` zaključava ESP-IDF na commit `6b6da3bcfd20af7c58b3285aa05753072ff02615`
- Serial Monitor na 115200 baud

Faze 2–8 koriste ESP-IDF NVS, Wi-Fi, Bluetooth Classic PAN, esp_http_client i cJSON API-je.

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

ESP-IDF se može pokrenuti i izravno: nakon instalacije pinanog commita i alata pokrenuti `export.sh`, zatim iz direktorija firmwarea koristiti:

```sh
idf.py build
idf.py -p PORT flash
idf.py -p PORT monitor
```

Prvi build preko ESP-IDF Component Managera dohvaća `espressif/cjson`; za to je potrebna internetska veza.

`pio run -e esp32dev` provjerava kompajliranje firmwarea. Prijenos na pločicu nije potreban za izgradnju i treba ga pokušati samo kada je ESP32-WROOM-32 fizički spojen te je odabran ispravan serijski priključak. Ne koristiti naredbu za potpuno brisanje flasha jer se serijski broj i identitet čuvaju u NVS particiji.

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

Pri pokretanju serijski monitor prikazuje poruku o pokretanju, verziju firmwarea, ID-jeve i status mreže na hrvatskom jeziku. Svakih pet sekundi ispisuje se stanje PAN/Wi-Fi veze i lokalnog poslužitelja. Poruke loggera imaju razine `GREŠKA`, `UPOZORENJE`, `INFO` i `OTKLANJANJE_POGREŠAKA`; zadana razina je `INFO`, pa se poruke za otklanjanje pogrešaka ne ispisuju.

## Faza 7 – vibro motori

`VibrationManager` pretvara odstupanje izvan mrtve zone u neblokirajuće vibracijske impulse: odstupanje ulijevo aktivira lijevi motor, a odstupanje udesno desni motor. Nepoznato odstupanje i lokacija unutar mrtve zone zaustavljaju oba motora. Impuls traje 250 ms u ciklusu od 600 ms, a simulirana snaga je 180/255.

Zadani način rada je simulacija (`SMARTSTICK_VIBRATION_SIMULATION 1`); Serial Monitor ispisuje promjene stanja lijevog i desnog motora bez upravljanja GPIO-ima. PWM koristi LEDC na 200 Hz i 8-bitnu razlučivost, ali se ne aktivira dok simulacija nije isključena i dva sigurna, različita GPIO pina nisu zadana u lokalnom `include/secrets.h`. Pwm izlaz odbija nedodijeljene, iste ili rezervirane pinove. Motore ne spajati izravno na ESP32 GPIO: koristiti odgovarajući tranzistorski/driver sklop i vanjsko napajanje prema specifikaciji motora. Fizičko ožičenje još nije potvrđeno ni testirano.

Host test provjerava lijevi i desni motor, pulsiranje, zaustavljanje u mrtvoj zoni i odbijanje neispravnog pokretanja:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -I include -I src \
  src/motors/VibrationManager.cpp test/host/test_vibration.cpp \
  -o /tmp/smartstick_vibration_test
/tmp/smartstick_vibration_test
c++ -std=c++11 -Wall -Wextra -Werror -I include -I src \
  src/motors/VibrationManager.cpp test/host/test_voice_feedback.cpp \
  -o /tmp/smartstick_voice_feedback_test
/tmp/smartstick_voice_feedback_test
```

## Faza 8 – mikrofon i glasovne naredbe

`MicrophoneManager` zasad simulira jednokratni mono WAV zapis tišine (PCM, 16 kHz, 16-bit) jer model i ožičenje fizičkog mikrofona nisu potvrđeni. Nakon prve uspješne veze s backendom firmware jednom šalje taj zapis u pozadinskom FreeRTOS zadatku, bez blokiranja navigacijske petlje. Ovo provjerava prijenos i obradu audio formata, ali tišina nije govor i sama ne može pokrenuti rutu.

Ovlašteni uređaj šalje WAV na `POST /api/device/voice-command`. Backend koristi postojeći Whisper.cpp servis; prepoznate naredbe poput „Odvedi me do …”, „Želim ići do …”, „Postavi odredište na …” i „Možeš li me odvesti do …” daju tekst odredišta. Ispred podržane naredbe može se reći „molim”, „molim te” ili „molim vas”. Primjer „Molim te, nemoj me odvesti do …” nije podržana naredba; parser općenito ne razumije sve negacije ni višestruke naredbe. Ruta se stvara automatski samo uz točno jedan geokodirani rezultat, valjanu pješačku rutu i lokaciju tog uređaja staru najviše pet minuta. Kod neprepoznate naredbe, više kandidata, nedostupnih servisa ili zastarjele lokacije ruta se ne stvara. Uređajem pokrenute sesije nemaju pojedinačnog vlasnika i vidljive su samo korisnicima koji za osobu imaju ovlast `navigation:read`; obavijesti o polasku i dolasku šalju se samo korisnicima s pripadajućim ovlastima.

Backend prepoznaje i konkretni spojeni zapis „Odvedime do …”, koji je opažen pri lokalnoj transkripciji. To ne jamči ispravnu transkripciju ostatka naredbe: bez potvrde korisnika može se dobiti neželjeno odredište. Stvarno snimanje i vibracijske potvrde treba isprobati na fizičkoj opremi.

Za planirani INMP441 postoji eksperimentalni `I2sMicrophone`, koji prima I2S uzorke na 16 kHz. Kod tipke, snimanja i slanja backendu povezan je s glavnom petljom, ali **stvarni način je zadano isključen** i nije provjeren na fizičkoj opremi. Simulacija i dalje jednom šalje testnu tišinu.

Stvarni način zahtijevao bi isključivanje simulacije, izričito uključivanje `SMARTSTICK_EXPERIMENTAL_VOICE_ENABLED` te odabir zasebnih pinova mikrofona i tipke u lokalnoj konfiguraciji. Zadane vrijednosti pinova su `-1`, a nevaljani, rezervirani ili međusobno preklopljeni pinovi, uključujući pinove motora, odbijaju se. Tipka koristi interni pull-up i aktivna je na niskoj razini; odabir lijevog/desnog I2S kanala mora odgovarati stvarnom modulu. Ova provjera ne potvrđuje ožičenje ni sigurnost konkretne pločice. Ne uključivati način rada prije potvrde hardvera i testiranja u kontroliranim uvjetima.

Snimanje se pokreće jednim stabilnim pritiskom tipke; držanje tipke ne pokreće ponovne snimke. I2S prijem uključuje se tek tijekom snimanja te se nakon njega isključuje. Ako nema veze s backendom, dovoljno memorije, valjanog zvuka ili uspješnog odgovora, naredba ne dobiva potvrdu uspjeha. Nakon većine pogrešaka moguć je novi pokušaj; nakon kvara zaustavljanja I2S kanala može biti potrebno ponovno pokretanje uređaja. Tijekom obrade glasovne naredbe, koja može trajati do 125 sekundi, ostali uređajski zahtjevi prema backendu čekaju; njihov učinak na navigaciju nije fizički potvrđen.

Eksperimentalni način predviđa kratke impulse **oba motora**: jedan prije snimanja, dva za prihvaćen odgovor backenda s rutom, tri za neuspjeh. Potvrda uspjeha **ne potvrđuje da je prepoznato željeno odredište**. Početni impuls završava prije početka snimanja. Ako se pojavi navigacijsko upozorenje, ono ima prednost: glasovna potvrda se preskače ili prekida i ne ponavlja naknadno. Potvrda se može preskočiti i ako je druga još u tijeku; pritisak tijekom obrade neće pokrenuti novi impuls. Korisnik zato neće uvijek dobiti glasovnu povratnu informaciju.

Poseban zadatak upravlja motorima i kad glas nije uključen, kako mrežni poziv u glavnoj petlji ne bi blokirao raspored impulsa i istek simuliranog GPS-a. Nove navigacijske upute ipak ovise o glavnoj petlji i mogu kasniti; raspoređivanje zadataka, reakcija na prekide i najdulje trajanje impulsa nisu potvrđeni na ESP32. Pri neuspjelom pokretanju ili radu vibro izlaza glasovna tipka se isključuje, a pokušava se zaustaviti motor; zaustavljanje nije zajamčeno kod kvara izlaza. Nakon prekoračenja čekanja početne potvrde isključuju se i vibracijski izlazi do ponovnog pokretanja. Zadani motori su simulirani: tada nema fizičke vibracije. **Ni vibracijske potvrde ni fizičko djelovanje nisu testirani; sustav nije spreman za samostalno kretanje.**

`I2sMicrophone::record` koristi `VoiceCapture` za eksperimentalno ograničeno snimanje u mono PCM WAV: čeka početak signala najviše dvije sekunde, završava nakon oko 0,6 sekundi tišine i odbija snimku dulju od tri sekunde umjesto da je pošalje odrezanu. Zahtijeva pozivateljev spremnik od 96 044 bajta; raspoloživost te memorije na uređaju s uključenim mrežama nije potvrđena. Pogreška čitanja, nedostatak govora, preduga snimka ili premalen spremnik vraćaju različit rezultat i ne daju duljinu za slanje. Radni spremnik briše se pri neuspjehu; nakon uspjeha pozivatelj ga mora obrisati pomoću `clearVoiceBuffer` nakon obrade. To nije jamstvo sigurnog brisanja svih kopija iz memorije.

Detekcija se zasad temelji na fiksnom pragu jakosti, ne na pouzdanom razlikovanju govora od buke: može propustiti tih govor ili prepoznati buku kao govor. Prag, završetak rečenice, utjecaj navigacijskih vibracija na mikrofon i ponašanje u stvarnim uvjetima treba testirati i doraditi prije uporabe s korisnicima.

Pretvorba kanala može se provjeriti na računalu:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -I src \
  test/host/test_i2s_pcm.cpp -o /tmp/smartstick_i2s_pcm_test
/tmp/smartstick_i2s_pcm_test
c++ -std=c++11 -Wall -Wextra -Werror -I src \
  test/host/test_voice_capture.cpp -o /tmp/smartstick_voice_capture_test
/tmp/smartstick_voice_capture_test
c++ -std=c++11 -Wall -Wextra -Werror -I src \
  test/host/test_voice_button.cpp -o /tmp/smartstick_voice_button_test
/tmp/smartstick_voice_button_test
c++ -std=c++11 -Wall -Wextra -Werror -I test/host/stubs -I src \
  src/audio/I2sMicrophone.cpp test/host/test_i2s_microphone.cpp \
  -o /tmp/smartstick_i2s_microphone_test
/tmp/smartstick_i2s_microphone_test
```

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

## Faza 9 – telemetrija i stabilnost

Uređaj uz GPS šalje verziju firmwarea te simuliranu bateriju od 80 %, temperaturu baterije od 28 °C, stanje GPS simulacije i stanje simuliranih prepreka. `gps_status` označava je li GPS simulator pokrenut, a ne dostupnost fizičkog GPS prijamnika. `obstacle_status` je trenutačno fiksno 0, bez simulirane prepreke; stvarne prepreke nisu provjerene. Ti podaci nisu stvarna mjerenja; backend i korisničko sučelje označavaju ih kao simulaciju. SOS i pad ne simuliraju se niti šalju bez stvarnog izvora. Za stvarne podatke potrebni su odgovarajući senzori, ožičenje i njihovi upravljački programi.

Novi firmware dohvaća konfiguraciju nakon povezivanja i zatim pokušava ponovno svakih 30 sekundi. Valjani `sensorIntervalSeconds` određuje razmak slanja simuliranih senzora i baterije; prvi zapis nakon povezivanja šalje se odmah, prije prvog dohvata. Promjena intervala računa se od zadnjeg pokušaja slanja. Na neuspjeli dohvat ili nevaljan odgovor zapisuje se upozorenje i zadržava zadnji valjani interval u RAM-u; nakon restarta zadana je vrijednost 60 sekundi. Glasovni zadatak i ostale mrežne radnje mogu odgoditi obradu, a sam je HTTP dohvat sinkron. `telemetryIntervalSeconds` i `gpsIntervalSeconds` još se ne primjenjuju. Novi firmware i stvarni HTTP tok još nisu ispitani na uređaju.

Host provjera konfiguracije i rasporeda, iz direktorija `SmartStick-Firmware/`:

```sh
cc -std=c99 -I managed_components/espressif__cjson/cJSON -c managed_components/espressif__cjson/cJSON/cJSON.c -o /tmp/smartstick_config_cjson.o
c++ -std=c++11 -Wall -Wextra -Werror -I src -I managed_components/espressif__cjson/cJSON test/host/test_sensor_configuration.cpp /tmp/smartstick_config_cjson.o -o /tmp/smartstick_sensor_config_test
/tmp/smartstick_sensor_config_test
```

Pripremljen je zaseban NVS red za najviše 16 SOS događaja. Svaki dobiva trajno spremljen redni identifikator; isti se identifikator ponovno šalje nakon neuspjeha, a poslužitelj deduplicira ponovljeni događaj. Kad je red pun, `enqueue()` vraća `Full` i ne prepisuje stare događaje. Budući okidač mora pozvati red u glavnoj petlji i korisniku jasno prijaviti svaki neuspjeh upisa ili pun red; trenutačno nema okidača ni takve korisničke povratne informacije. Na grešku pohrane red se zaustavlja do ponovnog pokretanja bez automatskog brisanja NVS-a. Brisanje ili vraćanje stare kopije NVS-a može izgubiti događaje ili ponoviti identifikatore.

Kad je backend dostupan, firmware pokušava poslati najstariji događaj najviše jednom u pet sekundi. Uklanja ga tek nakon što backend potvrdi da je obavijest spremljena barem jednom trenutačno ovlaštenom skrbniku i nakon uspješnog spremanja promjene u NVS. Bez skrbnika događaj ostaje u redu, a ostala komunikacija može nastaviti raditi. Ako se potvrda izgubi, slanje se može ponoviti; potvrda spremljene obavijesti **ne potvrđuje da ju je skrbnik primio ili pročitao**. Stariji backend bez polja `alertsWithRecipients` ne daje potrebnu potvrdu, pa novi firmware zadržava događaj; stariji firmware može ukloniti događaj i bez skrbnika. Potrebno je ažurirati obje komponente. Za vrijeme glasovnog zadatka slanje čeka. SOS red nije testiran na fizičkom NVS-u, prekidu napajanja ili stvarnoj isporuci i ne smije se koristiti za hitne situacije.

SOS se veže uz posljednju potvrđenu osobu i jedinstveni ID pojedine dodjele iz statusa backenda. Ako je dodjela promijenjena, uključujući povratak istoj osobi, događaj ostaje blokiran. Događaj bez potvrđene dodjele također ostaje blokiran; pri migraciji NVS formata 1 u 2 stari se događaji čuvaju kao nevezani. Prvi blokirani događaj zadržava i sve kasnije u FIFO redu. Administratorsko razrješenje još ne postoji. Postojeću dodjelu bez ID-a administrator mora ponovno spremiti; do tada novi SOS nema pouzdanu potvrdu dodjele. Postupak ne briše NVS automatski.

Ako uspješan HTTP status nema valjane identifikatore dodjele, firmware uklanja samo spremljenu potvrdu dodjele, a ne događaje. Vezani događaji ostaju blokirani dok se ponovno ne potvrdi njihova ista dodjela; novi događaji ostaju nevezani i ne vežu se naknadno. Ako spremanje promjene u NVS ne uspije, SOS red se zaustavlja do ponovnog pokretanja. Kad odgovora poslužitelja uopće nema, zadržava se zadnja potvrđena dodjela za izvanmrežni rad; ona ne dokazuje tko fizički koristi uređaj.

Lokalno blokirani događaj sam po sebi ne ubrzava redovitu provjeru statusa, zadano svakih 30 sekundi. Ako poslužitelj odbije SOS zbog promijenjene dodjele, firmware traži novu provjeru statusa na sljedećoj prilici, bez čekanja redovitog intervala; veza ili glasovni zadatak mogu je odgoditi. Obje vrste odbijanja zadržavaju događaj. Ponašanje još nije ispitano na uređaju.

Dok je najstariji događaj lokalno blokiran, firmware ne pokušava slanje i ne ponavlja isto lokalno upozorenje svakih pet sekundi. Kad ponovno postane prikladan za slanje, može se pokušati odmah ako od posljednjeg stvarnog pokušaja prošlo barem pet sekundi ili pokušaja još nije bilo. Odbijanje poslužitelja ne dokazuje točan razlog nepotvrđene dodjele. Stvarni pokušaji bez skrbnika ili s odbijanjem poslužitelja i dalje se mogu ponavljati i zapisivati. Ovakav raspored nije ispitan na uređaju.

Novi firmware pri prvom očitanju i promjeni broja ili lokalnog stanja reda ispisuje dijagnostičku poruku na serijski priključak. Razlikuje prazan i nedostupan red, nevezani događaj, nepotvrđenu ili promijenjenu dodjelu te događaj koji čeka potvrdu; dodatno upozorava kad je red pun. Taj sažetak ne ispisuje identifikatore osobe, dodjele ni događaja. Drugi serijski zapisi i dalje mogu sadržavati osjetljive podatke. Sažetak ne potvrđuje vezu, postojanje skrbnika ni dostavu. To nije korisniku vidljivo upozorenje niti alat za administratorsko razrješenje. Dijagnostika nije učitana ni ispitana na uređaju.

Najprije ažurirati backend, zatim firmware: ažurirani backend odbija stari SOS bez ID-a, a novi firmware sa starim backendom nema potvrdu dodjele. SOS nije dostupan tijekom prijelaza. Ako je uređaj fizički predan drugoj osobi bez promjene dodjele ili prije nego što uređaj sazna za nju, sustav ne može sam otkriti tko ga koristi. Zahtjev prihvaćen neposredno prije promjene može završiti obradu nakon promjene.

Host provjere, iz direktorija `SmartStick-Firmware/`:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -I src test/host/test_sos_queue.cpp -o /tmp/smartstick_sos_queue_test
/tmp/smartstick_sos_queue_test
c++ -std=c++11 -Wall -Wextra -Werror -I test/host/stubs -I src src/telemetry/NvsSosStorage.cpp test/host/test_nvs_sos_storage.cpp -o /tmp/smartstick_sos_nvs_test
/tmp/smartstick_sos_nvs_test
cc -std=c99 -I managed_components/espressif__cjson/cJSON -c managed_components/espressif__cjson/cJSON/cJSON.c -o /tmp/smartstick_sos_cjson.o
c++ -std=c++11 -Wall -Wextra -Werror -I src -I managed_components/espressif__cjson/cJSON test/host/test_sos_response.cpp /tmp/smartstick_sos_cjson.o -o /tmp/smartstick_sos_response_test
/tmp/smartstick_sos_response_test
```

Wi-Fi i Bluetooth PAN ponovno se povezuju nakon prekida, a nakon povratka mreže firmware odmah ponovno provjerava backend. GPS simulacija nastavlja se tijekom prekida. U RAM-u zadržava samo najnoviju lokaciju; nakon oporavka veze šalje se ona, a međutočke propuštene tijekom prekida ne spremaju se naknadno. Ako slanje ne uspije, sljedeći pokušaj koristi posljednju raspoloživu točku. Po ponovnom pokretanju uređaja podaci iz RAM-a se gube.

Izolirani host test provjerava odbijanje slanja bez veze, neuspjelo slanje i slanje najnovije lokacije nakon oporavka. Ne simulira rad Bluetooth ili Wi-Fi upravljačkog programa:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -I include -I src \
  src/gps/GPSSimulator.cpp src/navigation/RouteManager.cpp \
  test/host/test_latest_location.cpp -o /tmp/smartstick_latest_location_test
/tmp/smartstick_latest_location_test
```

Za integracijske testove koristiti zasebnu lokalnu MongoDB instancu:

```sh
TEST_MONGODB_URI=mongodb://127.0.0.1:27017 node --test \
  tests/device-telemetry.test.js tests/realtime.integration.test.js
```

## Plan provjere stvarnog hardvera

Ovi koraci nisu potvrda da su moduli trenutačno podržani:

1. Utvrditi točne modele modula, njihovo napajanje, raspoložive priključke i ožičenje prije spajanja. Trenutačno GPS i mikrofon nemaju implementirano stvarno očitanje, a motori su zadano simulirani.
2. Za svaki stvarni ulaz ili izlaz prvo dodati i provjeriti odgovarajući upravljački program; sačuvati odvojeni simulacijski način. Bez potvrđenog izlaza ne oslanjati se na upozorenja uređaja.
3. U kontroliranom okruženju provjeriti snimanje poznatog govora, prepoznavanje, odbijanje nejasnih naredbi i rad bez mreže. Zabilježiti očekivani i stvarni rezultat bez spremanja osobnih glasovnih snimki bez pristanka.
4. Odvojeno provjeriti pouzdanost GPS-a, smjer oba motora, nedostupnost senzora, prekid mreže i ponovno pokretanje. SOS, pad i isporuku skrbniku ne proglašavati pouzdanima bez odgovarajućih modula i potpunih testova.
5. Zabilježiti verzije firmwarea i backenda, korištene module, rezultate i ograničenja u izvještaju; ne koristiti uređaj kao jedini oslonac pri kretanju.

## Mrežna arhitektura i Bluetooth

Bluetooth Serial/SPP nije isto što i Bluetooth PAN/BNEP. SmartStick je PANU klijent; kod konfiguriranog naziva sam traži mobitel, a bez njega čeka uparivanje koje pokrene mobitel. Vidljivost na popisu mobitela ovisi o podršci mobitela. Bluetooth tethering mora biti omogućen da bi ESP32 mogao uspostaviti PANU→NAP vezu i dobiti IP adresu. Nesigurni legacy PIN zahtjevi se odbijaju. Budući da uređaj nema zaslon ni tipku za potvrdu, prihvaća SSP bez usporedbe koda; Bluetooth naziv nije dokaz identiteta. Uparivati samo u pouzdanom okruženju. Wi-Fi STA hostname i Bluetooth naziv ESP32 postavljaju se na `SmartStick` uz prvih šest znakova `serialNumber`; taj Wi-Fi hostname nije access-point SSID.

## Izvori kompatibilnosti

- [PlatformIO: Espressif ESP32 Dev Module](https://docs.piolabs.com/hardware/boards/espressif32/esp32dev)
- [PlatformIO: Espressif 32 platforma](https://docs.platformio.org/en/latest/platforms/espressif32.html)
- [Espressif ESP-IDF: Bluetooth PAN API za ESP32](https://docs.espressif.com/projects/esp-idf/en/release-v6.2/esp32/api-reference/bluetooth/esp_pan.html)
- [ESP-IDF: NVS](https://docs.espressif.com/projects/esp-idf/en/release-v6.2/esp32/api-reference/storage/nvs_flash.html)
