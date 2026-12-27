# SmartStick

SmartStick je planirani sustav za podršku osobama pri kretanju i njihovim skrbnicima. Trenutačno su izrađeni temelji poslužitelja, prijava korisnika te upravljanje osobama, uređajima, ovlastima i evidentiranim privolama. Sustav još nije spreman za upotrebu u stvarnoj navigaciji ili situacijama o kojima ovisi sigurnost osobe.

## Tehnologije i struktura

Potrebni su Node.js 20.19 ili noviji i MongoDB. Poslužitelj koristi Express, Mongoose, bcrypt, dotenv, Helmet i express-rate-limit.

- `server.js` – pokretanje i zaustavljanje poslužitelja.
- `src/app.js` – Express aplikacija i provjera zdravlja.
- `src/config/` – provjera konfiguracije.
- `src/middleware/` – obrada pogrešaka.
- `src/models/` – korisnici, sesije, osobe, uređaji, ovlasti i privole.
- `src/routes/` i `src/services/` – API, autentifikacija i početni administrator.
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

Poslužitelj se neće pokrenuti bez valjane obavezne konfiguracije i veze s bazom. Poruke o pogreškama ne sadrže adresu baze ili vjerodajnice.

## Početni administrator

Prije prve prijave pokrenite sljedeće naredbe u interaktivnoj ljusci. Zamijenite ime, prezime i e-adresu; lozinka se unosi zasebno bez prikaza na zaslonu:

```sh
export ADMIN_NAME='Ime' ADMIN_SURNAME='Prezime' ADMIN_EMAIL='admin@example.com'
printf 'Lozinka: '; IFS= read -rs ADMIN_PASSWORD; printf '\n'; export ADMIN_PASSWORD
npm run create-admin
unset ADMIN_NAME ADMIN_SURNAME ADMIN_EMAIL ADMIN_PASSWORD
```

Lozinka mora imati najmanje 12 znakova i najviše 72 UTF-8 bajta. Alat sprema samo bcrypt hash lozinke. Kreiranje je jednokratno; istodobni pokušaji ne mogu kreirati dva početna administratora. Ako se proces prekine tijekom kreiranja, provjerite postoji li administrator prije ručnog uklanjanja zapisa `_id: "initial-admin"` iz kolekcije `bootstrap_locks`. Nemojte uklanjati taj zapis ako administrator postoji.

## API

`GET /api/health` vraća HTTP 200 i `{"status":"ispravno","baza":"povezana"}` kada je baza povezana. Ako veza s bazom nije dostupna, vraća HTTP 503 i `{"status":"nedostupno","baza":"nepovezana"}`.

- `POST /api/auth/login` prima JSON s poljima `email` i `password`. Uspješan odgovor sadrži `token`, `expiresAt` i `user`. Prijava je ograničena na 10 pokušaja po IP adresi u 15 minuta.
- `POST /api/auth/logout` opoziva trenutačnu prijavu.
- `GET /api/auth/me` vraća trenutačnog korisnika.
- `GET /api/users?page=1` administratoru vraća do 50 korisnika te podatke `page` i `hasMore`. Dostupne su stranice 1–9999.
- `POST /api/users` administratoru omogućuje kreiranje skrbnika (`name`, `surname`, `email`, `password`). Novi račun uvijek ima ulogu `user`.

Za zaštićene rute pošaljite zaglavlje `Authorization: Bearer <token>`. Token vrijedi osam sati, u bazi se čuva samo njegov hash, a odjava ga odmah opoziva. Deaktiviran korisnik ne može koristiti postojeću sesiju. Uloge su isključivo `admin` i `user`. Samostalna registracija, uređivanje i deaktivacija korisničkih računa još nisu implementirani.

Token je potrebno čuvati kao tajnu, ne stavljati ga u URL ili zapisnike i koristiti isključivo preko HTTPS-a. Ograničenje prijava trenutačno je po procesu; za više instanci potreban je zajednički spremnik ograničenja. Iza obrnutog proxyja zadana konfiguracija ne prepoznaje stvarnu IP adresu klijenta, pa je prije produkcije potrebno sigurno podesiti pouzdani proxy i ograničavanje prijava.

Testove pokrenite naredbom `npm test`. Integracijski test autentifikacije zahtijeva MongoDB i uključuje se s `TEST_MONGODB_URI=mongodb://127.0.0.1:27017 npm test`; stvara i na kraju briše zasebnu nasumično imenovanu testnu bazu.

## Osobe, uređaji i ovlasti

Sve sljedeće rute zahtijevaju prijavu; stvaranje i izmjena dostupni su samo administratoru:

- `GET /api/persons` i `GET /api/persons/:id` vraćaju osobe kojima korisnik ima pristup. `POST /api/persons` prima `name` i `surname`; `PATCH /api/persons/:id` mijenja `name`, `surname` ili `isActive`.
- `GET /api/devices` i `GET /api/devices/:id` vraćaju dostupne uređaje. `POST /api/devices` prima `deviceId`, `serialNumber` i neobavezni `firmwareVersion`. `PATCH /api/devices/:id` mijenja `firmwareVersion` ili `isActive`.
- `PUT /api/devices/:id/person` povezuje uređaj s osobom čiji je identifikator u polju `personId`; `null` prekida povezivanje. Osoba može imati najviše jedan povezani uređaj. Veza se sprema na uređaju, bez zasebnog dupliciranog polja na osobi.
- `POST /api/devices/:id/rotate-token` zamjenjuje tajni token uređaja. Token se vraća samo pri kreiranju ili rotaciji, a u bazi se čuva samo hash. Sigurno ga sačuvajte; API za autentifikaciju i komunikaciju uređaja još nije implementiran.
- `GET /api/access` i `GET /api/consents` administratoru prikazuju povijest zapisa. Popisi osoba, uređaja, ovlasti i privola podržavaju `?page=1` i vraćaju najviše 50 zapisa uz `page` i `hasMore`.
- `POST /api/access` prima `userId`, `personId` i `permissions`. `POST /api/consents` prima ista polja te `attested: true`, tekst privole `notice`, oznaku dokaza `evidenceReference` i vrijeme stvarnog davanja `consentedAt` u UTC ISO obliku s milisekundama, primjerice `2026-01-01T12:00:00.000Z`. Oznaka dokaza ne treba sadržavati dodatne osobne podatke.
- `DELETE /api/access/:id` i `DELETE /api/consents/:id` opozivaju zapis, ali zadržavaju povijest s vremenom i administratorom opoziva. Za isti par korisnika i osobe istodobno može postojati najviše jedna aktivna ovlast i jedna aktivna privola; za izmjenu opsega najprije opozovite stari zapis.

Podržane su odvojene ovlasti `person:read` i `device:read`. Skrbnik dobiva pojedinu ovlast ako je uključena u aktivnu dodjelu **ili** aktivnu privolu. Opoziv privole ne ukida pristup koji još proizlazi iz aktivne dodjele, i obrnuto; po potrebi opozovite oba zapisa. Deaktivacija osobe ili uređaja skriva ih od skrbnika, ali ne opoziva postojeće dodjele i privole: ponovna aktivacija može vratiti pristup.

Lokacija nije uključena u odgovore o uređaju: budući API za lokaciju mora zasebno provjeravati odgovarajuće ovlasti.

Administrator potvrđuje da je privola stvarno pribavljena; sustav ne može sam provjeriti njezinu dobrovoljnost, dokaz ni pravnu osnovu dodjele. Prije produkcije potrebno je uspostaviti postupke za informiranje osobe, provjeru i čuvanje dokaza, obradu opoziva i primjenjive pravne osnove. Povijest zapisa ovlasti i privola nije zamjena za potpun audit svih administratorskih radnji.

## Sljedeće faze

Navigacija, praćenje lokacije, senzori, Socket.IO, web-sučelja, ESP32 API i Whisper.cpp još nisu implementirani. Kontrole pristupa tim podacima, cjeloviti audit i dodatne sigurnosne i privatnosne mjere moraju se provesti prije korištenja sustava u produkciji.
