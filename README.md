# SmartStick

SmartStick je planirani sustav za podršku osobama pri kretanju i njihovim skrbnicima. Trenutačno su izrađeni temelji poslužitelja, administratorsko sučelje i korisničko sučelje za skrbnike. Sustav još nije spreman za upotrebu u stvarnoj navigaciji ili situacijama o kojima ovisi sigurnost osobe.

Detaljna procjena nalazi se u [stanju sustava](SYSTEM_STATUS.md), [poznatim problemima](KNOWN_ISSUES.md) i [izvještaju testiranja](TEST_REPORT.md).

## Tehnologije i struktura

Potrebni su Node.js 20.19 ili noviji i MongoDB. Projekt zadržava tu donju kompatibilnost, ali za javni deployment koristite Node.js 24 jer su linije 20 i 22 dosegle kraj podrške ([službeni raspored](https://nodejs.org/en/about/eol)). Poslužitelj koristi Express, Mongoose, bcrypt, dotenv, Helmet i express-rate-limit; karta koristi lokalno poslužene Leaflet, MapLibre i OpenStreetMap podatke. Neobavezna lokalna obrada zvuka koristi instalirane FFmpeg i Whisper.cpp.

- `server.js` – pokretanje i zaustavljanje poslužitelja.
- `src/app.js` – Express aplikacija i provjera zdravlja.
- `src/config/` – provjera konfiguracije.
- `src/middleware/` – obrada pogrešaka.
- `src/models/` – korisnici, sesije, osobe, uređaji, ovlasti i privole.
- `src/routes/` i `src/services/` – API, autentifikacija i početni administrator.
- `src/public/admin/` – HTML, CSS i JavaScript administratorskog sučelja.
- `src/public/user/` – HTML, CSS i JavaScript sučelja za skrbnike.
- `scripts/create-admin.js` – jednokratno kreiranje početnog administratora.
- `tests/` – automatski testovi.

## Instalacija i konfiguracija

1. Pokrenite MongoDB i stvorite lokalnu konfiguraciju:

   ```sh
   cp .env.example .env
   ```

2. U `.env` postavite `MONGODB_URI` na adresu svoje MongoDB baze. Ako baza zahtijeva autentifikaciju, upotrijebite njezinu vezu s odgovarajućim vjerodajnicama. Datoteku `.env` nemojte dijeliti ni uključivati u repozitorij.
3. Instalirajte ovisnosti naredbom `npm install`.
4. Pokrenite aplikaciju naredbom `npm start`, ili tijekom razvoja naredbom `npm run dev`.

Postavke su:

| Varijabla | Opis |
| --- | --- |
| `MONGODB_URI` | Obavezna MongoDB adresa. |
| `PORT` | Port poslužitelja; zadano `3000`. |
| `HOST` | Adresa za slušanje; zadano `0.0.0.0`. |
| `NODE_ENV` | `development`, `test` ili `production`; zadano `development`. |
| `TRUST_PROXY` | `false` (zadano) ili `loopback` uz `HOST=127.0.0.1`, `::1` ili `localhost` i lokalni obrnuti proxy. |
| `OSM_TILES_DIR` | Lokalni direktorij PNG pločica karte; zadano `./tiles`. |
| `NOMINATIM_URL` | Neobavezna početna adresa privatnog lokalnog Nominatima, primjerice `http://127.0.0.1:8080`. |
| `VALHALLA_URL` | Neobavezna početna adresa privatne lokalne Valhalle, primjerice `http://127.0.0.1:8002`. |
| `WHISPER_ENABLED` | Uključuje lokalni Whisper.cpp servis; zadano `false`. |
| `WHISPER_CPP_PATH` | Putanja ili naredba Whisper.cpp CLI-ja; zadano `whisper-cli`. |
| `WHISPER_MODEL_PATH` | Lokalna putanja do preuzetog Whisper modela; obavezna ako je servis uključen. |
| `FFMPEG_PATH` | Putanja ili naredba FFmpeg-a; zadano `ffmpeg`. |
| `WHISPER_LANGUAGE` | ISO oznaka jezika, zadano `hr`; `auto` prepušta prepoznavanje modelu. |
| `WHISPER_THREADS` | Broj CPU dretvi, od 1 do 16; zadano `2`. |
| `WHISPER_TIMEOUT_MS` | Vremensko ograničenje svakog lokalnog procesa, od 1 do 300 sekundi; zadano `120000`. |
| `WHISPER_MAX_AUDIO_BYTES` | Najveća veličina ulaznog zvuka, od 1 KiB do 25 MiB; zadano `26214400`. |

Poslužitelj se neće pokrenuti bez valjane obavezne konfiguracije i veze s bazom. Poruke o pogreškama ne sadrže adresu baze ili vjerodajnice.

Whisper.cpp je opcionalan i zadano isključen. Za aktivaciju zasebno instalirajte FFmpeg i `whisper-cli`, postavite `WHISPER_ENABLED=true` i navedite postojeći lokalni model u `WHISPER_MODEL_PATH`; modeli se ne preuzimaju automatski i nisu dio repozitorija. Ovlašteni uređaj šalje mono PCM WAV na `POST /api/device/voice-command` (najviše pet sekundi); ruta koristi `req.app.locals.whisper` za lokalnu transkripciju, prepoznaje hrvatske naredbe za odredište te pokreće pješačku rutu samo ako postoji točno jedan geokodirani rezultat i svježa lokacija uređaja. Dvosmisleno odredište ili nedostupni servisi ne pokreću rutu. FFmpeg lokalno pretvara ulaz u mono 16 kHz WAV, a Whisper.cpp vraća tekst. Whisper servis ograničava ulaz na 25 MiB, trajanje na pet minuta i obradu vremenom konfiguracije; uređajski endpoint dodatno ograničava WAV na pet sekundi. Privremeni WAV se zapisuje u mapu privremenih datoteka operacijskog sustava i briše nakon obrade; izvorni ulaz i transkript ne spremaju se u bazu. Brisanje privremene datoteke nije sigurno brisanje s diska. Ako servis nije uključen, uređajski endpoint izričito vraća `WHISPER_DISABLED`.

## Početni administrator

Prije prve prijave pokrenite sljedeće naredbe u interaktivnoj ljusci. Zamijenite ime, prezime i e-adresu; lozinka se unosi zasebno bez prikaza na zaslonu:

```sh
export ADMIN_NAME='Ime' ADMIN_SURNAME='Prezime' ADMIN_EMAIL='admin@example.com'
printf 'Lozinka: '; IFS= read -rs ADMIN_PASSWORD; printf '\n'; export ADMIN_PASSWORD
npm run create-admin
unset ADMIN_NAME ADMIN_SURNAME ADMIN_EMAIL ADMIN_PASSWORD
```

Lozinka mora imati najmanje 12 znakova i najviše 72 UTF-8 bajta. Alat sprema samo bcrypt hash lozinke. Kreiranje je jednokratno; istodobni pokušaji ne mogu kreirati dva početna administratora. Ako se proces prekine tijekom kreiranja, provjerite postoji li administrator prije ručnog uklanjanja zapisa `_id: "initial-admin"` iz kolekcije `bootstrap_locks`. Nemojte uklanjati taj zapis ako administrator postoji.

## Administratorsko sučelje

Nakon pokretanja poslužitelja otvorite `/admin` na njegovoj adresi, primjerice `http://localhost:3000/admin` pri lokalnom razvoju, i prijavite se administratorskim računom. Sučelje obuhvaća nadzornu ploču, korisnike, osobe, uređaje, povezivanja, ovlasti i evidentirane privole.

Nadzorna ploča prikazuje primljene SOS signale i dojave mogućeg pada, promjene mrežnog stanja uređaja te uspješne administratorske promjene korisnika, osoba, uređaja, ovlasti i privola. Prikazuju se vrsta, vrijeme i, za događaje uređaja, interni identifikator uređaja; ne pohranjuju se imena, adrese ni koordinate u dnevnik aktivnosti. Navigacijski događaji nisu uključeni. Popis se osvježava svakih 30 sekundi dok je nadzorna ploča vidljiva. Bilježenje počinje uključivanjem ove verzije i ne popunjava ranije događaje. Događaji stariji od sedam dana isključuju se iz prikaza, a MongoDB ih fizički briše naknadno.

Bilježenje nije transakcijski ni zajamčeno potpun revizijski dnevnik: pogreške upisa bilježe se u zapisniku poslužitelja, ali ne poništavaju uspješnu radnju. Sam prikaz nije sustav hitnog obavještavanja i ne zamjenjuje provjeru isporuke obavijesti.

Administratorska stranica i njezina skripta zahtijevaju prijavu i ulogu `admin`; stranica za prijavu dostupna je bez prijave. Prijava preglednika koristi `HttpOnly`, `SameSite=Strict` kolačić, a ne pohranu tokena u JavaScriptu. Za promjene putem kolačića potreban je zahtjev s HTTP zaglavljem `X-SmartStick-Request: 1`; aplikacija ne dopušta CORS pristup drugim izvorima. U produkciji je kolačić označen `Secure`, pa je za pristup potreban HTTPS. Pristupne podatke, tokene uređaja i kolačiće potrebno je čuvati kao tajne.

## Sučelje za skrbnike i karta

Otvorite `/user`, primjerice `http://localhost:3000/user`, i prijavite se računom koji je kreirao administrator. Samostalna registracija nije omogućena. Administratorska i korisnička prijava koriste odvojene kolačiće pa mogu biti aktivne istodobno u istom pregledniku.

Sučelje prikazuje osobe, dostupne podatke uređaja, posljednju lokaciju, povijest lokacija, senzorske zapise i vlastite obavijesti. Kada je Socket.IO veza dostupna, odabrana osoba i uređaj osvježavaju se događajima uživo; nakon ponovnog spajanja osvježava se i trenutačni prikaz. Simulirane lokacije izravno spremljene u bazu objavljuju se preko MongoDB Change Streama. Karta i povijest provjeravaju se i svakih 10 sekundi dok je stranica vidljiva kao pričuva. Na karti se aktivna planirana ruta prikazuje automatski, a crta se skraćuje od projekcije lokacije na izračunatu geometriju. Ne dodaju se ravni spojevi od lokacije ili polazišta do rute ni od rute do adrese. Kraj rute ne mora biti na adresi. Obavijesti o polasku i dolasku sadrže identifikator i serijski broj uređaja, ime osobe te polazište i odredište; polazište se unosi pri pripremi rute, a ako je prazno prikazuju se koordinate. Kod stvarne lokacije obavijest o polasku šalje se nakon udaljavanja najmanje 20 m od polazišta, unutar 40 m od izračunate rute. Dolazak se bilježi samo ako su zbroj udaljenosti od odredišta i prijavljene GPS pogreške najviše 50 m te je poslano vrijeme GPS očitanja staro najviše 30 sekundi i nije u budućnosti. Ako vrijeme očitanja ili pogreška nedostaju, ruta ostaje aktivna. Lokacija bez vremena ipak se sprema s vremenom primitka i može biti prikazana; za prijavu dolaska potrebno je novo očitanje s vremenom. Točnost i vrijeme ovise o uređaju i njegovom satu te ne jamče stvarni dolazak. Kod GPS simulacije na uređaju polazak se prijavljuje na početku izračunate rute, a završetak na njezinoj zadnjoj točki, ne nužno na adresi; obavijest je označena kao simulacija. Geometrija se uređaju prenosi bez pojednostavljenja, u dijelovima; put i njegova pristupačnost nisu fizički potvrđeni. Prikazana lokacija može biti zastarjela i ne predstavlja sigurnu navigacijsku uputu.

Dugi uređajski put prenosi se u dijelovima do 512 točaka s preklapanjem jedne točke, uz identifikator sesije. Stariji firmware bez podrške za dijelove dobiva HTTP 422 za rutu dulju od 512 točaka i može zadržati prethodnu rutu; potrebno je ažurirati firmware i provjeriti trenutačnu rutu. Automatski prelazak između dijelova namijenjen je simulaciji GPS-a, a nije provjeren za fizički GPS ili na uređaju.

Korisnička karta prikazuje brzinu koju uređaj pošalje u `location.speed` (m/s, uz preračun u km/h), preostalu duljinu prikazanog dijela rute i procijenjeno vrijeme do cilja na temelju trenutačne brzine. Ako nema rute ili brzine, odgovarajući podatak prikazuje se kao nedostupan.

Lokacije označene kao `simulation` u svim se prikazima označavaju kao simulirane, a stariji zapisi bez oznake prikazuju se s nepoznatim izvorom. Starije verzije aplikacije ne prikazuju tu oznaku: nemojte ih koristiti za pregled baze koja sadrži simulirane lokacije.

Za razvoj se može pokrenuti ograničena simulacija za već povezani aktivni uređaj:

```sh
POTVRDA_SIMULACIJE=da npm run simulate-ploce -- OZNAKA_UREĐAJA
```

Skripta dodaje 11 zapisa u bazu zadanu s `MONGODB_URI`, po jedan svakih 30 sekundi. To su izmišljene točke između približnih adresa tržnice i dvorane u Pločama, a ne provjerena pješačka ruta ni podaci stvarnog uređaja. MongoDB Change Stream uživo objavljuje simulirane lokacije kada baza podržava Change Streams; u suprotnom ostaje pričuvno osvježavanje svakih 10 sekundi. Zapisi ostaju u povijesti povezane osobe; nemojte pokretati simulaciju nad stvarnom poviješću bez odgovarajuće dozvole. Skripta ne mijenja uređaj ni njegov token, a zaustavlja se ako uređaj ili povezana osoba više nisu aktivni ili se povezanost promijeni. Pokretanje prekinite s `Ctrl+C`; već spremljeni zapisi ostaju u bazi.

Karta koristi lokalne OpenStreetMap podatke iz direktorija `OSM_TILES_DIR` ili zadanog `./tiles`. Podržane su PNG pločice u strukturi `{z}/{x}/{y}.png` za razine 0–19 i lokalna vektorska podloga za Ploče. Ako podloga nije dostupna, prikazuje se samo oznaka lokacije i jasna poruka. Pri korištenju vlastitih podataka poštujte uvjete licence i atribuciju izvora.

Za lokalnu kartu područja Ploča jednokratno pokrenite:

```sh
POTVRDA_PREUZIMANJA=da npm run download-ploce-map
```

Skripta preuzima javne podatke, stil, oznake i fontove s OpenFreeMapa u `OSM_TILES_DIR/ploce-vector` te neće prepisati postojeću kartu. Pružatelj pri preuzimanju vidi IP adresu i javno zadano područje Ploča, ali ne i identifikator uređaja ili trenutnu lokaciju. Nakon preuzimanja pregled karte ne šalje zahtjeve vanjskom servisu; izvan pripremljenog područja detaljna podloga može nedostajati. Podaci su dostupni prema uvjetima i atribuciji OpenStreetMapa i OpenMapTilesa. Zahtjevi prema vlastitom poslužitelju pločica također mogu otkriti područje pregleda, pa zaštitite pristup i konfigurirajte zapisnike u skladu s pravilima privatnosti.

## Priprema navigacije

U izborniku **Navigacija i rute** odaberite osobu, unesite naziv i koordinate odredišta te spremite nacrt. Za početak se uzima posljednja spremljena lokacija, zajedno s vremenom i oznakom izvora; ona može biti zastarjela ili simulirana. Nacrt se može završiti ili obrisati. Povijest je dostupna samo korisniku koji je stvorio sesiju, uz aktualne ovlasti za osobu, lokaciju i pregled navigacije.

Pretraživanje odredišta i izračun pješačke rute zahtijevaju zasebno postavljene privatne Nominatim i Valhalla servise. Oni nisu uključeni ni automatski instalirani. Dok nisu postavljeni, pretraživanje i izračun vraćaju poruku da servis nije dostupan; ručni unos i spremanje nacrta i dalje rade. Postavljena adresa ne potvrđuje da servis radi. Zahtjevi se mogu slati samo na numeričke adrese `127.0.0.1` ili `[::1]`, bez putanje, korisničkih podataka, parametara ili preusmjeravanja. Konfigurirajte isključivo servise kojima vjerujete: Nominatim prima traženo odredište, a Valhalla početne i odredišne koordinate. I lokalni servisi mogu voditi zapisnike ili prosljeđivati podatke, pa ih treba odgovarajuće osigurati.

Na računalu na kojem su servisi zasebno pripremljeni za Hrvatsku, u lokalnom `.env` mogu se postaviti adrese:

```sh
NOMINATIM_URL=http://127.0.0.1:28566
VALHALLA_URL=http://127.0.0.1:28567
```

Nakon promjene ponovno pokrenite aplikaciju. Servisi i njihovi podaci nisu dio repozitorija i moraju raditi na istom računalu kao aplikacija. Pripremljeni OpenStreetMap podaci su presjek i ne ažuriraju se automatski; pokrivenost i točnost nisu zajamčene, osobito uz granicu izvatka. Lokalni Nominatim pripremljen bez Wikipedia/Wikidata podataka može slabije rangirati rezultate. Podaci za izračun ruta ne proširuju automatski prikaz podloge karte, koja je zasad detaljno pripremljena za područje Ploča. Postojećim korisnicima administrator po potrebi mora dodijeliti navigacijske ovlasti.

Izračunata ruta može se prikazati na karti i ostaje u pripadajućoj sesiji. Rute nisu provjerene za sigurnost, pristupačnost ni pouzdanost i nisu upute za kretanje. ESP32 firmware šalje simuliranu GPS telemetriju; stvarni GPS prijamnik i provjera stvarnog kretanja još nisu integrirani. Završetak pripreme rute ne znači da je osoba prošla rutu.

Otvoreni nacrti i planirane rute istječu sedam dana nakon posljednje promjene, a završene sesije sedam dana nakon završetka. Istekli zapisi odmah se isključuju iz API-ja; MongoDB TTL ih fizički briše naknadno, ne nužno u točno vrijeme isteka. Pravilo se odnosi samo na navigacijske sesije i spremljene rute, ne na povijest lokacija.

## API

`GET /api/health` vraća HTTP 200 i `{"status":"ispravno","baza":"povezana"}` kada je baza povezana. Ako veza s bazom nije dostupna, vraća HTTP 503 i `{"status":"nedostupno","baza":"nepovezana"}`.

- `POST /api/auth/login` prima JSON s poljima `email` i `password`. Uspješan odgovor sadrži `token`, `expiresAt` i `user`. Prijava je ograničena na 10 pokušaja po IP adresi u 15 minuta.
- `POST /api/auth/web-login` uz zaglavlje `X-SmartStick-Request: 1` prijavljuje administratora u preglednik pomoću kolačića, bez vraćanja tokena u JSON odgovoru. Dijeli ograničenje pokušaja prijave s ostalim prijavama.
- `POST /api/auth/user-web-login` na isti način prijavljuje skrbnika s ulogom `user`, uz zaseban kolačić. Korisničko sučelje šalje `X-SmartStick-Context: user` za odabir tog kolačića pri pozivima API-ja.
- `POST /api/auth/logout` opoziva trenutačnu prijavu.
- `GET /api/auth/me` vraća trenutačnog korisnika.
- `GET /api/users?page=1` administratoru vraća do 50 korisnika te podatke `page` i `hasMore`. Dostupne su stranice 1–9999.
- `POST /api/users` administratoru omogućuje kreiranje skrbnika (`name`, `surname`, `email`, `password`). Novi račun uvijek ima ulogu `user`.
- `PATCH /api/users/:id` administratoru omogućuje promjenu imena, prezimena, e-adrese, telefona i statusa skrbnika. Uloga se ne može mijenjati ovom rutom.
- `GET /api/admin/dashboard` administratoru vraća broj korisnika, aktivnih osoba, uređaja te aktivnih uređaja na mreži i izvan mreže.
- `GET /api/admin/activity?page=1` administratoru vraća do 10 događaja iz posljednjih sedam dana te `page` i `hasMore`.
- `GET /api/locations?personId=<id>&page=1` vraća povijest lokacija osobe za koju postoje ovlasti pregleda osobe i lokacije.
- `GET /api/notifications?page=1` vraća samo vlastite obavijesti za aktivne osobe za koje postoje ovlasti pregleda osobe i obavijesti. `PATCH /api/notifications/:id/read` označava dostupnu obavijest kao pročitanu.
- `GET /api/map/config` skrbniku javlja postoji li lokalni direktorij pločica i je li pripremljen lokalni vektorski stil.
- `POST /api/device/telemetry` prima podatke uređaja samo uz `Authorization: Bearer <token-uređaja>`. Tijelo može sadržavati `batteryLevel` od 0 do 100 i neobavezni `batterySource`, `firmwareVersion`, `location` s koordinatama i neobaveznim `accuracy`, `speed` u m/s, `heading` i UTC `timestamp`, do 16 numeričkih očitanja `sensors: [{ type, value, unit, source }]` te do četiri `alerts: [{ type, eventId }]`. Izvori baterije i senzora su `device` ili `simulation`; bez izvora pretpostavlja se `device`, a `batterySource` se može poslati samo uz `batteryLevel`. Simulirana očitanja označena su i u korisničkom sučelju. Podržane su samo izričite vrste upozorenja `sos` i `fall`; nema automatskih pragova za puls ili druge senzore. `eventId` mora biti stabilan i jedinstven za događaj uređaja kako bi se izbjeglo stvaranje duplikata obavijesti. Svaki uspješan zahtjev ažurira javljanje uređaja; nakon dvije minute bez javljanja uređaj prelazi izvan mreže, a provjera se izvršava svakih 30 sekundi.
- Odgovor telemetrije sadrži `alertsReceived` (broj zaprimljenih događaja) i `alertsWithRecipients` (broj događaja za koje je u trenutku obrade postojala ili je spremljena obavijest barem jednom trenutačno ovlaštenom skrbniku). Ponovljeni događaj s postojećom odgovarajućom obavijesti broji se kao spremljen; sukob vrste ili osobe kod istog identifikatora i primatelja vraća `409 ALERT_EVENT_CONFLICT`. To nije potvrda da je skrbnik vidio obavijest. Za automatsko zadržavanje SOS-a bez skrbnika potrebni su i ažurirani backend i odgovarajući firmware.
- SOS u `alerts` mora sadržavati i `personId` i `assignmentId` dobivene iz statusa uređaja. Nedostajući identifikator vraća `409 SOS_PERSON_REQUIRED`, a promijenjena ili nepotvrđena dodjela `409 SOS_ASSIGNMENT_CHANGED`; događaj treba ostati u uređaju. Svaka nova dodjela dobiva novi ID, uključujući povratak istoj osobi nakon odspajanja. Administrator mora ponovno spremiti postojeću dodjelu bez ID-a; nema automatske migracije baze. Red obrađuje događaje redom pa stari ili nevezani SOS može blokirati kasnije, a administratorsko razrješenje još ne postoji.
- Novi firmware nakon uspješnog odgovora statusa bez valjane dodjele uklanja prethodnu potvrdu, ali čuva SOS događaje: ranije vezane blokira, a nove sprema nevezano. Kad status nije dostupan, zadržava posljednju potvrdu za izvanmrežni rad. To ne potvrđuje tko fizički koristi uređaj.
- Novi firmware priprema i lokalni serijski sažetak broja SOS događaja, razloga lokalne blokade i punog reda, bez identifikatora u tom sažetku. To nije upozorenje skrbniku ni potvrda dostave; drugi serijski zapisi mogu sadržavati osjetljive podatke. Nije još ispitan na uređaju.
- Lokalno blokirani SOS ne pokreće dodatne provjere statusa; odbijanje promijenjene dodjele od poslužitelja pokreće provjeru na sljedećoj prilici. Događaj ostaje u redu u oba slučaja.
- Lokalno blokirani SOS ne pokreće ponovne pokušaje slanja ni ponavljajuće lokalno upozorenje. Nakon prestanka blokade vrijedi razmak od pet sekundi od posljednjeg stvarnog pokušaja; ponašanje nije ispitano na uređaju.
- `GET /api/device/config` i `GET /api/device/status` zahtijevaju token uređaja. Dohvat konfiguracije i statusa računa se kao javljanje uređaja; status uz mrežno stanje, bateriju, vrijeme posljednjeg javljanja i verziju firmwarea vraća `assignedPersonId` i `assignmentId` (ili `null` za staru nepotvrđenu dodjelu).
- Backend i firmware potrebno je ažurirati zajedno: prvo ažurirani backend odbija SOS starog firmwarea bez identifikatora, a novi firmware sa starim backendom ne može potvrditi novu dodjelu. Tijekom prijelaza SOS nije dostupan. Provjera dodjele pri prihvatu ne može otkriti fizičku predaju uređaja drugoj osobi bez odgovarajuće administrativne promjene; već prihvaćen zahtjev može dovršiti obradu nakon promjene dodjele.
- `POST /api/device/voice-command` zahtijeva token uređaja i `Content-Type: audio/wav`; prihvaća mono 16-bitni PCM WAV od 16 kHz, najviše pet sekundi. Za prepoznato odredište, jedan rezultat pretrage, svježu lokaciju i izračunatu rutu vraća 201 s transkriptom, odredištem i sesijom. Nevaljan zvuk vraća 400, neprepoznata naredba 422, nepostojeće odredište 404, a dvosmisleno odredište ili nedostupna svježa lokacija 409. Nedostupna ili neuspješna obrada vraća pogrešku, ne simuliranu rutu. Jedan rezultat pretrage ne jamči da je transkripcija ispravna.
- Konfiguracija uređaja zadano postavlja slanje telemetrije i GPS uzorkovanje svakih 30 sekundi te senzorsko uzorkovanje svakih 60 sekundi. Administrator je mijenja kroz `PATCH /api/devices/:id/config` s poljima `telemetryIntervalSeconds`, `gpsIntervalSeconds` i `sensorIntervalSeconds`. Interval slanja ograničen je na 15–90 sekundi, ostali na 15–3600 sekundi, a GPS/senzorski interval ne može biti kraći od intervala slanja. Novi ESP32 firmware primjenjuje samo `sensorIntervalSeconds` na slanje simulirane baterije i senzora; ostala dva intervala još ne primjenjuje. GPS simulacija tijekom kretanja šalje točke češće radi praćenja skretanja. Novi firmware još nije učitan ni ispitan na uređaju.
- `GET /api/sensors?personId=<id>&page=1` skrbniku vraća do 50 senzorskih očitanja uz zasebne ovlasti za pregled osobe i senzora. Senzorski zapisi istječu sedam dana nakon primitka. Obavijest o SOS-u ili mogućem padu sprema se samo za aktivne korisnike s ovlastima `person:read` i `notification:read`.
- Socket.IO koristi istu prijavu korisničkog preglednika. Klijent ne može proizvoljno birati sobe: `person:subscribe` prihvaća `personId` i kanale `location`, `device` i `sensor`, a poslužitelj provjerava ovlasti pri ulasku i ponovno prije svake isporuke. Potrebne su `person:read` uz odgovarajuću ovlast kanala; `person:unsubscribe` napušta odobrene sobe. Događaji su `location:update`, `device:update` (status, baterija i zadnje javljanje), `sensor:update` i `alert:new`; obavijesti se šalju samo prijavljenom vlasniku obavijesti uz ponovnu provjeru ovlasti. Preglednik se automatski ponovno povezuje; API ostaje dostupan i bez aktivne realtime veze.
- `GET /api/navigation/services` vraća jesu li lokalni servisi konfigurirani, bez provjere njihove dostupnosti. `POST /api/navigation/geocode` prima `personId` i `query` te pretražuje lokalni Nominatim.
- `GET /api/navigation/sessions?personId=<id>&page=1` vraća vlastite neistekle sesije bez geometrije; `GET /api/navigation/sessions/:id` uključuje spremljenu rutu. `POST /api/navigation/sessions` prima `personId` i `destination: { label, point: { latitude, longitude } }`, a početak uzima iz posljednje lokacije osobe.
- `POST /api/navigation/sessions/:id/route` izračunava rutu za nacrt putem lokalne Valhalle; `POST /api/navigation/sessions/:id/finish` završava pripremu, a `DELETE /api/navigation/sessions/:id` briše vlastitu sesiju. Zahtjevi koji koriste nedostupan servis vraćaju pogrešku, ne simuliranu rutu.

Za zaštićene rute pošaljite zaglavlje `Authorization: Bearer <token>` ili koristite kolačić administratorskog preglednika. Token vrijedi osam sati, u bazi se čuva samo njegov hash, a odjava ga odmah opoziva. Deaktiviran korisnik ne može koristiti postojeću sesiju. Uloge su isključivo `admin` i `user`. Samostalna registracija i uređivanje vlastitog profila još nisu implementirani.

Token je potrebno čuvati kao tajnu, ne stavljati ga u URL ili zapisnike i koristiti isključivo preko HTTPS-a. Ograničenje prijava trenutačno je po procesu; za više instanci potreban je zajednički spremnik ograničenja. Iza Nginxa na istom računalu postavite `TRUST_PROXY=loopback` i vežite aplikaciju na `HOST=127.0.0.1`; nemojte vjerovati proxy zaglavljima ako se aplikacija može izravno dosegnuti s javne mreže.

## Testiranje, sigurnost i deployment

`npm test` pokreće provjere API-ja, prijave, autorizacije, Socket.IO i lokalnog Whisper servisa. Integracijski testovi zahtijevaju MongoDB i uključuju se s `TEST_MONGODB_URI=mongodb://127.0.0.1:27017 npm test`; stvaraju i na kraju brišu zasebne nasumično imenovane testne baze. GitHub Actions workflow pokreće ih uz MongoDB na Node.js 20, 22 i 24 te provjerava produkcijske npm ovisnosti.

Sigurnosne provjere uključuju `npm audit --omit=dev`, hashiranje lozinki i tokena, ograničenje pokušaja prijave, sigurne kolačiće, provjeru ovlasti pri svakoj Socket.IO isporuci i odbijanje drugog Origin-a. Audit paketa ne zamjenjuje penetracijski test, sigurnosnu reviziju poslužitelja ni postupke privatnosti i odgovora na incidente.

Predlošci za odabranu arhitekturu DigitalOcean Droplet + Nginx + systemd i MongoDB Atlas nalaze se u [deploy/digitalocean/README.md](./deploy/digitalocean/README.md). Deployment nije automatski: prije produkcije zasebno konfigurirajte DNS, TLS, Cloud Firewall, Atlas IP allowlist, privatne tajne i trajne datoteke karte.

## Osobe, uređaji i ovlasti

Sve sljedeće rute zahtijevaju prijavu; stvaranje i izmjena dostupni su samo administratoru:

- `GET /api/persons` i `GET /api/persons/:id` vraćaju osobe kojima korisnik ima pristup. `POST /api/persons` prima `name` i `surname`; `PATCH /api/persons/:id` mijenja `name`, `surname` ili `isActive`.
- `GET /api/devices` i `GET /api/devices/:id` vraćaju dostupne uređaje. `POST /api/devices` prima `deviceId`, `serialNumber` i neobavezni `firmwareVersion`. `PATCH /api/devices/:id` mijenja oznaku, serijski broj, verziju softvera ili status. Vrijednost `firmwareVersion: null` uklanja spremljenu verziju.
- `PATCH /api/devices/:id/config` administratoru mijenja intervale telemetrije, GPS-a i senzora; za trenutačne zadane vrijednosti i dopuštene raspone pogledajte opis API-ja uređaja. Novi firmware dohvaća `GET /api/device/config`, ali primjenjuje samo senzorski interval.
- `PUT /api/devices/:id/person` povezuje uređaj s osobom čiji je identifikator u polju `personId`; `null` prekida povezivanje. Osoba može imati najviše jedan povezani uređaj. Veza se sprema na uređaju, bez zasebnog dupliciranog polja na osobi.
- U administratorskim povezivanjima stara dodjela bez SOS ID-a prikazuje upozorenje. Nakon provjere osobe, administrator može ponovno odabrati isti uređaj i osobu preko „Poveži uređaj”. Time se ne razrješavaju već blokirani SOS događaji niti potvrđuje spremnost SOS-a za uporabu.
- `POST /api/devices/:id/rotate-token` zamjenjuje tajni token uređaja. Token se vraća samo pri kreiranju ili rotaciji, a u bazi se čuva samo hash. Sigurno ga sačuvajte; rotacija odmah onemogućuje sljedeće zahtjeve sa starim tokenom.
- `GET /api/access` i `GET /api/consents` administratoru prikazuju povijest zapisa. Popisi osoba, uređaja, ovlasti i privola podržavaju `?page=1` i vraćaju najviše 50 zapisa uz `page` i `hasMore`.
- `POST /api/access` prima `userId`, `personId` i `permissions`. `POST /api/consents` prima ista polja te `attested: true`, tekst privole `notice`, oznaku dokaza `evidenceReference` i vrijeme stvarnog davanja `consentedAt` u UTC ISO obliku s milisekundama, primjerice `2026-01-01T12:00:00.000Z`. Oznaka dokaza ne treba sadržavati dodatne osobne podatke.
- `DELETE /api/access/:id` i `DELETE /api/consents/:id` opozivaju zapis, ali zadržavaju povijest s vremenom i administratorom opoziva. Za isti par korisnika i osobe istodobno može postojati najviše jedna aktivna ovlast i jedna aktivna privola; za izmjenu opsega najprije opozovite stari zapis.

Podržane su odvojene ovlasti `person:read`, `device:read`, `location:read`, `sensor:read`, `notification:read`, `navigation:read` i `navigation:write`. Za pregled lokacija potrebne su i `person:read` i `location:read`; za senzore `person:read` i `sensor:read`; za obavijesti `person:read` i `notification:read`. Za pregled navigacijskih sesija potrebne su `person:read`, `location:read` i `navigation:read`; za pretraživanje, stvaranje, izračun, završavanje i brisanje potrebna je dodatno `navigation:write`. Postojeće dodjele ne dobivaju automatski navigacijske ovlasti. Skrbnik dobiva pojedinu ovlast ako je uključena u aktivnu dodjelu **ili** aktivnu privolu. Opoziv privole ne ukida pristup koji još proizlazi iz aktivne dodjele, i obrnuto; po potrebi opozovite oba zapisa. Deaktivacija osobe ili uređaja skriva ih od skrbnika, ali ne opoziva postojeće dodjele i privole: ponovna aktivacija može vratiti pristup.

Lokacija nije uključena u odgovore o uređaju; zasebni lokacijski API provjerava potrebne ovlasti.

Administrator potvrđuje da je privola stvarno pribavljena; sustav ne može sam provjeriti njezinu dobrovoljnost, dokaz ni pravnu osnovu dodjele. Prije produkcije potrebno je uspostaviti postupke za informiranje osobe, provjeru i čuvanje dokaza, obradu opoziva i primjenjive pravne osnove. Povijest zapisa ovlasti i privola nije zamjena za potpun audit svih administratorskih radnji.

## Sljedeće faze

Senzorski događaji ne zamjenjuju provjeru osobe; upozorenja ovise o ispravnosti uređaja, mreže i njegovih senzora. Trenutačno nema potvrde primitka od skrbnika, automatskog pozivanja službi, pragova za medicinske senzore ni navigacije uživo. Cjeloviti audit, pravila čuvanja i brisanja lokacija te dodatne sigurnosne i privatnosne mjere moraju se provesti prije korištenja sustava u produkciji.
