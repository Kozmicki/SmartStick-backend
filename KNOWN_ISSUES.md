# Poznati problemi i ograničenja

Stanje pregleda: 28. prosinca 2026. Sustav nije spreman za uporabu kao sigurnosno navigacijsko pomagalo.

1. **Kritično – sigurnost rute i dolaska:** kraj izračunate rute ne mora biti na adresi, a put do ulaza i pristupačnost nisu potvrđeni. Pojednostavljenje geometrije za uređaj u `src/services/navigation-providers.js` može skratiti zavoje i nije dokazano sigurno. `src/services/navigation-arrivals.js` za stvarnu lokaciju koristi fiksni radijus od 50 m, bez uvažavanja nesigurnosti GPS-a.
2. **Kritično – upozorenja pri lošem GPS-u:** fizički GPS nije integriran. `SmartStick-Firmware/src/main.cpp` ne poništava prethodno odstupanje kada filtar odbije novu točku dok ruta postoji; prije podrške stvarnom GPS-u potrebno je utvrditi i testirati sigurno ponašanje pri lošim i zastarjelim podacima.
3. **Kritično – SOS i pad:** uređaj zasad nema stvarnu ručnu SOS aktivaciju, detektor pada ni trajni red za slanje. Backend prihvaća samo događaje koje uređaj doista pošalje; spremanje obavijesti nije potvrda da ju je skrbnik primio.
4. **Visoko – govor:** zadano se šalje jednokratna simulirana tišina. Eksperimentalni I2S način, tipka i vibracijske potvrde povezani su u kodu, ali nisu fizički testirani. Glasovni način je isključen, a motori su zadano simulirani. Potvrda može biti preskočena zbog navigacije ili druge potvrde; nije potvrda ispravnog odredišta. Prag jakosti ne razlikuje pouzdano govor od buke, a dostupnost 96 044 bajta memorije nije potvrđena na uređaju. Lokalni Whisper može pogrešno čuti odredište; dodatni oblici naredbe ne rješavaju pogrešnu transkripciju niti dodaju potvrdu odredišta.
5. **Visoko – podaci u prekidu:** `SmartStick-Firmware/src/telemetry/LatestLocation.h` čuva samo posljednju lokaciju u RAM-u; ostali uzorci i sadržaj RAM-a nakon restarta nisu sačuvani. Offline navigacija nije provjerena.
6. **Visoko – komunikacija:** uređaj koristi HTTP u privatnoj mreži i token zato nije šifriran na aplikacijskom sloju. Potrebni su provjera TLS certifikata, odgovarajuće upravljanje tajnama i nezavisna sigurnosna provjera.
7. **Visoko – mrežna kompatibilnost:** Bluetooth PAN povezivanje testirano je samo s jednim iPhoneom, a internet preko PAN-a nije dokazan. Bluetooth uparivanje nije dokaz dostupnosti interneta.
8. **Visoko – simulirani senzori i motori:** GPS, baterija, temperatura baterije, prepreke, mikrofon i zadani vibracijski izlazi ne predstavljaju stvarna mjerenja ili fizičko djelovanje. Nedostaje potvrda priključaka, napajanja i upravljačkih programa.
9. **Srednje – vibracije:** snaga je fiksna, bez prilagodbe udaljenosti i zasebne histereze. Smjer motora, odziv, trajanje impulsa i lažni impulsi nisu potvrđeni u stvarnom kretanju. Posebni zadatak eksperimentalnog glasovnog načina ne jamči pravodobnu novu navigacijsku informaciju ako je glavna petlja blokirana. Pogreška ili prekoračenje čekanja vibracija može isključiti navigacijske vibracije.
10. **Srednje – podešavanje intervala:** firmware ne preuzima administratorski zadane intervale telemetrije iz `/api/device/config`.
11. **Srednje – dugotrajni rad:** završni 15-minutni nadzor nije dovršen; dvije provjere nisu uspjele tijekom izmjena backenda. Potrebna je nova kontrolirana provjera bez ometanja i test stvarnog prekida napajanja.
12. **Srednje – sigurnosna i privatnosna obrada:** pravila čuvanja lokacija, oporavka, vanjskog obavještavanja i potpune revizije nisu završena. Dnevnik aktivnosti pohranjuje minimalne podatke, ali nije transakcijski audit.

Plan rješavanja i relevantne datoteke navedeni su u [SYSTEM_STATUS.md](SYSTEM_STATUS.md).
