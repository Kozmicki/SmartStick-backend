# DigitalOcean Droplet

Ovo su ručni predlošci za Ubuntu 24.04 LTS Droplet; ne stvaraju Droplet, DNS, bazu ni tajne i ne provode automatski deployment. Upute koriste Node.js 24 u produkciji, MongoDB Atlas te Nginx za HTTPS i Socket.IO WebSocket nadogradnje.

## Prije instalacije

1. Kreirajte Droplet i usmjerite DNS zapis domene na njegovu javnu adresu. Zabilježite izlaznu IPv4 adresu koja će se koristiti za Atlas allowlist. Ako dodijelite Reserved IP, nemojte pretpostaviti da je on i izlazna adresa: [konfigurirajte izlazno usmjeravanje](https://docs.digitalocean.com/products/networking/reserved-ips/how-to/outbound-traffic/) i provjerite izvornu adresu.
2. U DigitalOcean Cloud Firewallu dopustite SSH samo s administratorske IP adrese te javni TCP 80 i 443. Nemojte javno otvarati portove 3000 ili 27017.
3. U MongoDB Atlasu kreirajte zasebnog aplikacijskog korisnika s najmanjim potrebnim ovlastima i dopustite samo potvrđenu izlaznu IP adresu Dropleta. Koristite TLS MongoDB URI; postotno kodirajte posebne znakove u korisničkom imenu i lozinci.
4. Instalirajte sigurnosna ažuriranja, Node.js 24 i Nginx. Provjerite da je Node dostupan kao `/usr/bin/node`.
5. Kreirajte neprivilegiranog korisnika `smartstick`, direktorij aplikacije `/opt/smartstick`, konfiguraciju `/etc/smartstick` i trajni direktorij `/var/lib/smartstick/tiles`. Provjerite da korisnik aplikacije može čitati kartu, ali da servis nema pravo mijenjati datoteke aplikacije ili karte.

Node.js 20 i 22 ostaju u testnoj matrici radi postojeće kompatibilnosti projekta, ali više nisu prikladni za javno produkcijsko pokretanje ([službeni raspored podrške](https://nodejs.org/en/about/eol)). Za deployment koristite podržanu liniju Node.js 24.

## Tajne i pokretanje aplikacije

Klonirajte repozitorij u `/opt/smartstick`, zatim kao korisnik `smartstick` pokrenite `npm ci --omit=dev`. Stvorite privatnu systemd konfiguraciju; nemojte spremati tajne u repozitorij, GitHub Actions ili naredbenu povijest:

```sh
sudo install -o root -g smartstick -m 0640 /dev/null /etc/smartstick/smartstick.env
sudoedit /etc/smartstick/smartstick.env
```

U tu datoteku postavite najmanje:

```ini
MONGODB_URI=mongodb+srv://KORISNIK:URL_KODIRANA_LOZINKA@KLASTER/smartstick?retryWrites=true&w=majority
OSM_TILES_DIR=/var/lib/smartstick/tiles
```

Nginx i adresa aplikacije namjerno se vežu samo na loopback: systemd predložak postavlja `NODE_ENV=production`, `HOST=127.0.0.1`, `PORT=3000` i `TRUST_PROXY=loopback`. Nemojte te vrijednosti prepisivati u `smartstick.env`. Kopirajte lokalne pločice karte u `/var/lib/smartstick/tiles`; direktorij `tiles/` nije dio Gita i podaci se ne deployaju iz repozitorija. Nominatim i Valhalla ostaju isključeni dok nisu zasebno instalirani i dostupni na dopuštenim loopback adresama. Whisper.cpp je zadano isključen.

Instalirajte jedinicu i pokrenite aplikaciju:

```sh
sudo cp deploy/digitalocean/smartstick.service /etc/systemd/system/smartstick.service
sudo systemctl daemon-reload
sudo systemctl enable --now smartstick
sudo systemctl status smartstick
curl --fail http://127.0.0.1:3000/api/health
```

Zapisnike pregledajte s `sudo journalctl -u smartstick`. Ako `/usr/bin/node` ili staze direktorija na Dropletu odstupaju od predložaka, izmijenite jedinicu prije pokretanja.

## Nginx i HTTPS

Zamijenite `smartstick.example.com` u Nginx predlošcima stvarnom domenom. Najprije instalirajte i omogućite `nginx-acme-bootstrap.conf`, zatim pokrenite `sudo nginx -t` i ponovno učitajte Nginx:

```sh
sudo cp deploy/digitalocean/nginx-acme-bootstrap.conf /etc/nginx/sites-available/smartstick
sudo ln -s /etc/nginx/sites-available/smartstick /etc/nginx/sites-enabled/smartstick
sudo nginx -t
sudo systemctl reload nginx
```

Izdajte certifikat preko Certbota s webroot metodom:

```sh
sudo certbot certonly --webroot -w /var/www/html -d smartstick.example.com
```

Zatim omogućite `nginx-websocket-map.conf` u `/etc/nginx/conf.d/`, zamijenite privremeni HTTP poslužitelj s `nginx-smartstick.conf`, postavite domenu u predlošku i provjerite da su Certbot putanje certifikata ispravne. Pokrenite `sudo nginx -t` i `sudo systemctl reload nginx`. Provjerite automatsku obnovu certifikata. Nemojte omogućiti korisničku prijavu ni slati tokene dok HTTPS nije aktivan.

Predložak prosljeđuje stvarnu IP adresu kroz Nginx. Aplikacija vjeruje zaglavljima proslijeđivanja samo s loopbacka, a Node port nije javno dostupan; tako ograničavanje pokušaja prijave koristi IP klijenta bez povjerenja u proizvoljna dolazna zaglavlja.

## Ažuriranja i oporavak

Za svako izdanje preuzmite odabrani commit, pokrenite `npm ci --omit=dev` kao korisnik `smartstick`, a zatim `sudo systemctl restart smartstick`. Prije ažuriranja napravite provjerenu sigurnosnu kopiju Atlasa; odvojeno sigurnosno kopirajte lokalne pločice ako ih je teško ponovno pribaviti. Nakon pokretanja provjerite `GET /api/health`, TLS, prijavu, korisničke ovlasti i Socket.IO povezivanje preko WSS-a.

Ovaj predložak nije vanjski penetracijski test ni potvrda spremnosti za navigaciju ili medicinsku uporabu. Prije stvarnih korisničkih lokacija uspostavite nadzor, zakrpe operacijskog sustava, pričuvne kopije i probu vraćanja, postupanje s incidentima, politiku čuvanja podataka i neovisnu sigurnosnu provjeru.
