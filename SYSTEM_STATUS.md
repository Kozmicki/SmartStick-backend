# Stanje sustava SmartStick

Pregled: 28. prosinca 2026. Ovo je razvojni sustav, **nije sigurno navigacijsko pomagalo** i ne smije biti jedini oslonac pri kretanju. Testovi simulacije nisu dokaz rada sa stvarnim senzorima, ljudskim govorom ili u prometu.

## Implementirano i testirano u navedenom opsegu

- **Backend, računi i ovlasti:** Express, MongoDB, prijava, administratorsko i korisničko sučelje te ograničavanje pristupa osobama. Automatski testovi koriste izoliranu bazu. Vidjeti `src/app.js`, `src/routes/auth.js`, `src/services/person-access.js`, `src/public/`, `tests/auth.integration.test.js` i `tests/relationships.integration.test.js`.
- **Primitak telemetrije i upozorenja:** validacija telemetrije, provjera aktivnog uređaja i pridružene osobe, deduplikacija SOS/pad događaja i obavijesti za ovlaštene skrbnike testirani su u izoliranoj bazi. To **nije** test fizičkog SOS-a, detekcije pada ili stvarne dostave na telefon. Vidjeti `src/routes/device-telemetry.js`, `src/middleware/device-auth.js` i `tests/realtime.integration.test.js`.
- **Osnovna simulacija firmwarea:** host testovi prolaze za identitet, privatne IPv4 adrese, GPS simulator, filtar i geometriju rute, simulirane motore, simulirani mikrofon i posljednju lokaciju. To nisu testovi fizičkih modula. Vidjeti `SmartStick-Firmware/test/host/` i [izvještaj testiranja](TEST_REPORT.md).
- **Ispravak zapisa „Odvedime”:** parser prihvaća ovaj konkretni spojeni oblik bez izmjene teksta odredišta; dvosmisleni rezultati i dalje se odbijaju. Integracijski test koristi zamjenske servise. Vidjeti `src/services/voice-commands.js` i `tests/navigation.integration.test.js`.
- **Uljudni oblici naredbi:** podržani su „molim”, „molim te”, „molim vas” ispred postojeće naredbe te „možeš/možete li me odvesti do/na …”. Testiran je i primjer niječne naredbe bez stvaranja rute. To ne potvrđuje točnost prepoznavanja govora ni ispravnost odredišta.

## Djelomično implementirano

| Područje | Postojeće stanje i ograničenja | Glavne datoteke |
| --- | --- | --- |
| Veza uređaja i backenda | Wi-Fi i Bluetooth PAN imaju ponovno povezivanje, uređajski token i HTTP API. PAN uparivanje i dodjela IP-a prethodno su provjereni s jednim iPhoneom; pristup internetu preko PAN-a i drugi telefoni nisu potvrđeni. Komunikacija uređaja koristi HTTP u privatnoj mreži, bez produkcijskog TLS-a. | `SmartStick-Firmware/src/network/`, `src/middleware/device-auth.js`, `SmartStick-Firmware/README.md` |
| GPS i telemetrija | Firmware koristi samo GPS simulator; baterija, temperatura baterije i status prepreka također su simulirani. Backend čuva oznaku izvora. Postoji filtar, ali nema integriranog stvarnog GPS prijamnika ni terenske provjere. | `SmartStick-Firmware/src/gps/`, `SmartStick-Firmware/src/main.cpp`, `src/routes/device-telemetry.js` |
| Rute i dolazak | Valhalla daje pješačku geometriju, ali podaci i pristupačnost nisu fizički provjereni. API uređaja i karta ne dodaju zasebne ravne spojeve do adrese; simulacija završava na zadnjoj točki rute, koja ne mora biti adresa. Geometrija se prenosi u preklapajućim dijelovima; prvi dio duge rute učitan je na ESP32-u, ali cjelovit prolazak nije potvrđen. Stari firmware ne podržava duge rute i može zadržati staru rutu. Stvarni dolazak zahtijeva zbroj udaljenosti i prijavljene GPS pogreške do 50 m; starost lokacije nije provjerena. | `src/services/navigation-providers.js`, `src/routes/device-telemetry.js`, `src/services/navigation-arrivals.js` |
| Odstupanje i vibracije | Odbijeno očitanje, neuspjeli izračun i promjena rute poništavaju prethodno odstupanje. Zaseban zadatak ukida smjer nakon tri sekunde bez novog valjanog simuliranog očitanja, ali raspoređivanje zadataka, stvarni GPS i zaustavljanje fizičkog motora nisu potvrđeni. PWM i vibracijski uzorak postoje, ali zadano su simulirani; intenzitet je fiksan i nema zasebne histereze. | `SmartStick-Firmware/src/navigation/NavigationState.h`, `SmartStick-Firmware/src/navigation/NavigationSignal.h`, `SmartStick-Firmware/src/main.cpp`, `SmartStick-Firmware/src/motors/` |
| Govor i odredišta | Backend podržava ograničeni WAV, lokalni Whisper i nekoliko hrvatskih oblika naredbi. Simulirani mikrofon jednom šalje tišinu. Eksperimentalni I2S način, tipka, snimanje, slanje i vibracijske potvrde povezani su u kodu, ali nisu ispitani na stvarnoj opremi; glas je zadano isključen, a motori simulirani. Navigacija ima prednost te se potvrde mogu preskočiti. Memorija i prag govora nisu potvrđeni. Model može pogrešno prepoznati odredište; jedan geokodirani rezultat ne jamči da je ispravan. | `SmartStick-Firmware/src/audio/`, `SmartStick-Firmware/src/main.cpp`, `src/routes/device-voice.js`, `src/services/whisper.js`, `src/services/voice-commands.js` |
| Obavijesti i aktivnosti | Aplikacija sprema obavijesti i podržava oznaku pročitano; realtime isporuka ovisi o vezi i ovlastima. Dnevnik aktivnosti nije transakcijski ni zajamčeno potpun. Nije potvrđeno primanje push/SMS/poziva ni isporuka ili odgovor skrbnika u hitnoj situaciji. | `src/models/notification.js`, `src/routes/notifications.js`, `src/services/realtime.js`, `src/services/system-activity.js` |
| Prekid veze | Ponovno povezivanje postoji; tijekom prekida se u RAM-u zadržava samo posljednja lokacija, a ostali propušteni zapisi se gube. Nema trajnog reda čekanja ni dokazane offline navigacije. | `SmartStick-Firmware/src/telemetry/LatestLocation.h`, `SmartStick-Firmware/src/network/NetworkManager.cpp` |
| Sigurnost | Postoje provjere pristupa, validacija i zamjena tokena. Ograničenje prijava nije isto što i ograničenje uređajskih zahtjeva; mrežna i produkcijska sigurnost nisu neovisno revidirane. | `src/routes/auth.js`, `src/routes/devices.js`, `src/routes/device-telemetry.js`, `src/middleware/device-auth.js` |

## Nije implementirano ili nije dokazano

- Cjelovito stvarno snimanje i prepoznavanje govora na ESP32. Za razvoj su odabrani INMP441, tipka i vibracijska povratna informacija, ali fizički moduli i pinovi nisu potvrđeni.
- Naredbe za dom, najbližu ustanovu, poništavanje navigacije i ponavljanje uputa kao zasebne, sigurno potvrđene radnje; nema ni dokazane govorne povratne informacije štapa.
- Fizičko mjerenje GPS-a, prepreka, baterije i njezine temperature te odgovarajući upravljački programi. Potrebne module i ožičenje tek treba potvrditi.
- Ručno aktiviranje SOS-a na uređaju, trajno čekanje slanja, potvrda isporuke skrbniku i fizička detekcija pada. Za pad je potreban odgovarajući inercijski senzor i zasebna validacija algoritma; sam algoritam ne smije se predstavljati kao pouzdan bez pokusa.
- Trajna offline pohrana telemetrije/rute, prioritetni red, kontrola zauzeća, siguran oporavak nakon nestanka napajanja i završno testiranje pouzdanosti.
- Dokaz pristupačne rute, fizički test vibracijskih motora, cjelovito testiranje različitih telefona i dugotrajan rad s mjerenjem resursa.

## Prioriteti i plan izmjena

1. **Govor – sljedeći korak:** provjeriti vibracijske potvrde i prioritet navigacije na fizičkoj opremi, uključujući blokadu glavne petlje; provjeriti raspoloživu memoriju, stvarno ožičenje i sukobe GPIO pinova, eksperimentalni prag govora, ponovljeno snimanje te cijeli tijek na opremi. Ne uključivati neprovjereni fizički način po zadanim postavkama.
2. **Hrvatske naredbe:** proširivati `src/services/voice-commands.js` i `src/routes/device-voice.js` uz provjere nejasnoća, zasebne vrste naredbi i testove `tests/device-voice.test.js` te `tests/navigation.integration.test.js`. Za „kući”, „najbliže”, otkazivanje i ponavljanje najprije definirati podatke i ponašanje; ne nagađati odredišta.
3. **Navigacija i sigurnost:** provjeriti prijenos dijelova na opremi, nedostupnu povezanu rutu, dolazak i pouzdanost GPS-a u `src/services/navigation-arrivals.js` te firmware navigaciji i motorima. Testirati realne i rubne slučajeve bez tvrdnje o pristupačnosti.
4. **Offline i SOS:** nakon izbora trajne pohrane, ograničenja i politike prioriteta izraditi red s identifikatorima i ponovnim pokušajima u firmware telemetriji; uskladiti backend, obavijesti, potvrde i testove. Odvojeno razvijati SOS i detekciju pada nakon potvrde hardvera.
5. **TLS i operacije:** u firmware mreži i konfiguraciji uvesti provjeru certifikata i sigurno upravljanje ključevima, na backendu zaštitu uređajskih zahtjeva, nadzor, sigurnosne kopije i reviziju ovlasti. Ne uklanjati provjeru certifikata.
6. **Dokazi:** provesti dugotrajna, prekidna i integracijska ispitivanja na stvarnom hardveru, više mreža i telefona te dokumentirati očekivani i stvarni rezultat. Ni uspjeh pojedinog testa ne dokazuje sigurnost za samostalno kretanje.

Detaljni rizici su u [KNOWN_ISSUES.md](KNOWN_ISSUES.md), a rezultati i neizvedena ispitivanja u [TEST_REPORT.md](TEST_REPORT.md). Postojeći opis API-ja je u [README.md](README.md#api).
