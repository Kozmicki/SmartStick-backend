# Izvještaj testiranja

Datum: 29. prosinca 2026. Ovaj izvještaj razlikuje automatske testove, simulacije i neizvedene fizičke provjere.

## Izvedeni testovi

| Provjera | Očekivano | Stvarni rezultat i ograničenje |
| --- | --- | --- |
| Cijeli Node.js skup prije i poslije ispravka govora, uz zasebnu lokalnu MongoDB instancu | Svi postojeći testovi prolaze bez preskakanja integracijskih testova | **26/26 prošlo u oba pokretanja**, 0 preskočeno. Testovi koriste izdvojene baze i dijelom zamjenske vanjske servise; nisu dokaz rada stvarnog hardvera. |
| Identitet, privatne IPv4 adrese, GPS simulacija, navigacija i filtar, vibracije, mikrofon, posljednja lokacija | Sedam C++ host testnih programa uspješno završi | **7/7 prošlo**. Mikrofon i motori su simulirani; pohrana identiteta koristi zamjensku implementaciju. |
| INMP441 I2S sloj i pretvorba uzoraka | Firmware se gradi; host test izdvaja odabrani kanal i obrađuje rubne vrijednosti | **Build i host test prošli.** Eksperimentalni način je isključen prema zadanim postavkama; čitanje stvarnog mikrofona i I2S format na pločici nisu testirani. Postojeće upozorenje o zastarjeloj LEDC postavci ostaje. |
| Tipka i uređajski glasovni tok | Odskakivanje i držanje tipke ne stvaraju dodatne pritiske; nevaljani pinovi i pogreške odbijaju se; I2S radi samo tijekom snimanja | **Host testovi prošli** uz zamjenske I2S i backend implementacije, uključujući ponavljanje, prekid čitanja i neuspjelo slanje. Nisu korišteni fizička tipka, ESP32 ni stvarni backend u tom testu. |
| Vibracijske potvrde govora | Jedan, dva ili tri impulsa; navigacija prekida ili preskače potvrdu; pogreška izlaza ne daje uspjeh | **Dva host testa i ESP-IDF build prošli.** Testovi koriste zamjenski motor i ručno zadano vrijeme; raspoređivanje FreeRTOS zadataka, stvarno trajanje impulsa i rad s fizičkim uređajem nisu ispitani. |
| Geometrija i kraj simulirane rute | API i karta ne dodaju ravne spojnice; simulacija završava na zadnjoj točki rute, uz označenu obavijest | **5/5 ciljanih testova prošlo** s izoliranim MongoDB-om. Uključuju simulirani realtime događaj i računalni test prikaza karte; nisu terenski test ni provjera stvarne pješačke pristupačnosti. |
| Ruta u dijelovima | Dijelovi rekonstruiraju izvornu geometriju; stara sesija i međudijelovi ne dovršavaju novu rutu | **6/6 ciljanih Node.js testova i GPS host test prošli.** Testirani su API s izoliranim MongoDB-om i odvojena simulacija dvaju dijelova; nije testiran potpuni HTTP tok firmwarea na ESP32-u ni fizički GPS. |
| Prvi dio duge rute na ESP32-u | Uređaj učitava dio od 512 točaka bez pogreške parsera | **Prvi dio učitan nakon ispravka**, uz Bluetooth PAN i simulirani GPS. Prije ispravka odgovor od 23 554 bajta nije se mogao obraditi; nakon smanjenja međuspremnika ESP32 je učitao dio i poslao simuliranu lokaciju. Cjelovit završetak rute od 1781 točke još nije potvrđen. |
| Nevaljani GPS i promjena rute | Prethodno odstupanje se poništava, simulirani motor prestaje i novi valjani podatak može obnoviti smjer | **Host test navigacije, motora i GPS simulatora te ESP-IDF build prošli.** Test koristi zamjenske motore; glavna petlja i stvarni senzori nisu fizički ispitani. |
| Istek simuliranog GPS-a | Nakon 3000 ms bez nove navigacijske naredbe smjer se poništava; valjani novi podatak i preljev sata obrađuju se ispravno | **Host test s ručno zadanim vremenom i zamjenskim motorom te ESP-IDF build prošli.** Raspoređivanje FreeRTOS zadatka, stvarni prekid GPS-a i fizičko zaustavljanje motora nisu testirani. |
| Točnost GPS-a pri dolasku | Stvarna lokacija bez točnosti ili s prevelikom pogreškom ne završava rutu; dopuštena točnost i granica od 50 m završavaju rutu | **5/5 ciljanih Node.js testova prošlo** s izoliranim MongoDB-om. Provjerene su obavijesti i nepromijenjeno ponašanje simulacije; stvarni GPS nije testiran. |
| Starost GPS-a pri dolasku | Samo stvarno očitanje s poslanim vremenom starim do 30 sekundi, bez vremena u budućnosti, može završiti rutu; očitanje bez vremena ipak se sprema | **4/4 ciljanih Node.js testova prošlo** s izoliranim MongoDB-om. Provjerene su granice od 30 sekundi, zastarjelo i buduće vrijeme, nedostajuće vrijeme, obavijesti i simulacija. Sat i stvarni GPS uređaja nisu testirani. |
| Upozorenje o nepotvrđenoj ruti | Zadržana ruta nakon pogreške ili prekida stvara jednokratno upozorenje; nova potvrda i gubitak rute ispravno mijenjaju stanje | **Host testovi navigacije i GPS simulatora te ESP-IDF build prošli.** Test stanja koristi zadane ishode, a prekid mreže i serijski ispis nisu provjereni na ESP32-u. Firmware nije učitan na uređaj. |
| Ograničeno snimanje i WAV | Tišina, predugo trajanje i pogreške ne proizvode izlaz; valjan signal proizvodi WAV | Host testovi prošli; obrađen sintetički hrvatski glas dao je WAV koji backend prihvaća i lokalni Whisper transkribira u „Odvedime do dvorane.”, uz izdvojeno odredište „dvorane”. Nisu korišteni fizički mikrofon, ESP32, API prijenos ni izračun rute. Prag buke i memorija na uređaju nisu provjereni. |
| Ispravak prepoznavanja naredbe i integracijski tok s jednoznačnim i dvosmislenim rezultatom | „Odvedime do …” prepoznaje se; dvosmisleno odredište ne stvara rutu | **8/8 ciljanih Node.js testova prošlo** nakon izmjene. Integracijski tok koristi zamjensku transkripciju i navigacijske servise. |
| Uljudne hrvatske naredbe | Izdvaja se odredište iz podržanih uljudnih oblika; testirana niječna naredba ne stvara rutu | **5/5 ciljanih Node.js testova prošlo**, bez preskakanja, uz izolirani MongoDB i zamjensku transkripciju i navigacijske servise. Nisu korišteni fizički mikrofon ni stvarni glas. |
| Lokalni hrvatski sintetički govor nakon ispravka | Sintetički „Odvedi me do dvorane” transkribira se i izdvaja se odredište | Lokalni Whisper vratio je „Odvedime do dvorane.”, parser je izdvojio „dvorane”. To nije provjera stvarnog mikrofona, geokodiranja ni započinjanja rute. |
| Lokalna dostupnost | Backend i baza odgovaraju na provjeru zdravlja | Backend je vratio stanje ispravno i bazu povezanu. To nije dokaz dostupnosti s ESP32 ili interneta. |

Prethodno su na istom lokalnom modelu ispitane i sintetičke naredbe „Postavi odredište na autobusni kolodvor” (odredište izdvojeno) te „Odvedi me do autobusnog kolodvora u Pločama” (transkripcija sadržavala i druge pogreške). Rezultat triju sintetičkih primjera ne predstavlja procjenu točnosti modela.

## Ograničenja i testovi koji nisu provedeni

| Scenarij | Potreban očekivani rezultat | Stvarni rezultat |
| --- | --- | --- |
| Govor kroz fizički mikrofon, snimanje i slanje s ESP32 | Razumljiva naredba obrađena, nejasna odbijena ili potvrđena | **Nije provedeno:** mikrofon i upravljački program nisu potvrđeni. |
| Stvarna pješačka ruta, GPS odstupanje i fizički motori | Upute odgovaraju provjerenoj ruti i pouzdanosti GPS-a; nema lažnih smjernica | **Nije provedeno:** dostupni su samo simulator i host testovi. |
| Stvarni SOS/pad i primitak skrbnika | Upozorenje preživljava prekid, uz vidljivu potvrdu primitka | **Nije provedeno:** uređajska aktivacija i potpuna dostava nisu implementirane. |
| Dugotrajan rad, RAM, prekid napajanja, veliki broj zapisa i više uređaja | Stabilan rad i provjeren oporavak bez neprimijećenog gubitka kritičnih podataka | **Nije dovršeno:** raniji 15-minutni nadzor prekinut je nakon dva neuspjela očitanja; nije dokaz dugotrajne stabilnosti. |
| Bluetooth tethering i internet na više telefona | Ponovno povezivanje i stvarna dostupnost odabranih usluga preko svakog telefona | **Nije provedeno.** Ranije PAN uparivanje s jednim telefonom ne dokazuje pristup internetu. |
| Sigurna ruta do stvarnog ulaza i pristupačnost | Dostupna, fizički provjerena pješačka povezanost | **Nije provedeno:** podaci o pristupačnosti i završni spoj nisu potvrđeni. |
| TLS s provjerom certifikata i neovisna sigurnosna provjera | Pogrešan certifikat i neovlašteni pristup odbijaju se | **Nije provedeno:** uređaj trenutačno koristi HTTP. |

Testove ponavljati s izoliranom MongoDB instancom i bez diranja postojeće baze. Postojeće naredbe za firmware navedene su u [firmware dokumentaciji](SmartStick-Firmware/README.md), a naredba za Node.js testove u [README-u](README.md#testiranje-sigurnost-i-deployment).
