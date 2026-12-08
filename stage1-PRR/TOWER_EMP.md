# EMP tower sums: early trimming TB+4 i sesnaestine

Implementacija novih tehnickih uputa, pripremljena 8. prosinca 2026. Polazna verzija je
`lstolcar/hgcal-tpg-fe`, commit `2ea92a353cd8c2ee8e37ba0e2f56138f5b75fbd6`.

Primjenjuje se definicija iz odjeljka 3 dokumenta:
ako je T rezultat ranog trimminga, X su gornjih TB+4 bita zapisa
`0000 | T`, tj. `X = T >> 4`. Tablica se zatim primjenjuje na X i daje `k*X`.
Nakon tog umnoska nema jos jednog dijeljenja sa 16. Ovo nije algoritam
`(T*k) >> 4`: za T=31 i k=8 rezultat je 8, a ne 15.

## Pokretanje

Iz korijena repozitorija, uz vec pripremljene DemonstratorTools i HLS ovisnosti:

```bash
make -f Makefile.towers check
./EmulTowerPRRTest.exe --input tests/data/tower_emp/low_energy_emp.txt \
  --map-e tests/data/tower_emp/CE_E_test.vh \
  --map-h tests/data/tower_emp/CE_H_test.vh \
  --output output/TowerSumsEMP_early
```

I `make EmulTowerPRRTest.exe` sada delegira izgradnju u `Makefile.towers`.
Obrada i aritmeticki testovi su C++; ne otvara se ROOT datoteka. Za ovaj target
nisu potrebni ROOT ni yaml-cpp. Koriste se postojece datoteke
`EMPTools/CMSSWCode/L1Trigger/DemonstratorTools/{interface,src}` i HLS submodul.
Ako one jos nisu instalirane, prvo treba dovrsiti standardno postavljanje repozitorija.

Zadani ulaz je `input/stage1-PRR/EMPSample/rx_summary_60.txt`, a mape su
`input/stage1-PRR/Verilog/CE_{E,H}_dummy_20x30_241217.vh`.
Taj primjer ima 128 paketa, 60 parova linkova i 600 E/H pTT-ova po paketu,
ali sadrzi vrijednosti vece od 27 bita. Nova zadana provjera ga odbija.
Nije ga moguce pretvoriti u ispravan fizikalni uzorak promjenom MSB-a.

```bash
# Izricita stresna obrada starog PRR primjera:
./EmulTowerPRRTest.exe --input input/stage1-PRR/EMPSample/rx_summary_60.txt \
  --input-overflow saturate --output output/TowerSumsEMP_stress

# Detalji samo za prva dva paketa:
./EmulTowerPRRTest.exe --max-bx 2 --trace --input-overflow saturate \
  --output output/TowerSumsEMP_trace

# Primjer promjene prozora:
./EmulTowerPRRTest.exe --input-msb-e 18 --input-msb-h 18 --trim-bits 14 \
  --input-overflow saturate --output output/TowerSumsEMP_msb18
```

`--first-bx` i `--max-bx` biraju pakete po rednom broju, ne po cetverobitnom BX
zaglavlju koje se ponavlja. `--help` prikazuje sve parametre.

## Racunanje

1. Postojeci Utilities dekoderi daju puni `uint64_t`. Svaki valjani ulaz mora
   biti <=134217727. Zadana politika `--input-overflow reject` prijavljuje
   podrucje, indeks i vrijednost neispravnog ulaza. Nema tihog skaliranja.
   Opcija `--input-overflow saturate` zadrzava staru 27-bitnu saturaciju samo
   za izricito odabrane stresne analize; politika se zapisuje u `run.json`.
2. Early trimming zadrzava **TB+4** bitova. Zajednicka `tower::reduceBits`
   provjerava visoke bitove, saturira na sve jedinice ili dodaje prvi donji
   odbaceni bit. Ako zaokruzivanje prenese jedinicu izvan sirine, saturira.
3. Zero extension dodaje cetiri vodece nule; to ne mijenja numericku vrijednost.
   Iz tog TB+8-bitnog zapisa izdvajaju se gornjih TB+4 bita: `X = T >> 4`.
   Donja cetiri bita odbacuju se bez novog zaokruzivanja u ovom koraku.
4. `tower::sixteenthsFromX(X,k)` implementira svih 16 redaka tablice iskljucivo
   posmacima, zbrajanjem i oduzimanjem, pa se doprinosi `k*X` zbrajaju.
   Cetiri gornje nule daju prostor za mnozenje s najvise 16; svaki doprinos
   stane u TB+4 bita. Ne odbacuju se jos cetiri bita nakon tablice.
   E dozvoljava do 6, H do 25 doprinosa. Preuski akumulator prijavljuje gresku.
5. Ista funkcija za saturaciju i zaokruzivanje reducira sumu na **tocno 19 bita**.
   Zasebni MSB parametri odredjuju prozor. Zavrsno skracivanje nema dodatna 4 bita.
6. Zadrzan je postojeci zavrsni 4E4M encoder. Saturirani konacni 19-bitni
   rezultat daje `0xFF`. Saturacija ulaza sama ne forsira konacni `0xFF`.

| Korak | Zadana sirina / parametri |
| --- | --- |
| Dekodirani ulaz | 27 bita, provjera prije obrade |
| TB | 14 |
| Early trimming T | TB+4 = 18 bitova, MSB=17, bitovi 17..0 |
| Prosireni registar | TB+8 = 22 bita, cetiri vodece nule |
| X | T>>4; 14 znacajnih bitova unutar 18-bitnog polja |
| Pojedinacni doprinos kX | najvise 18 bitova |
| E/H akumulator | 21 / 23 bita |
| Zavrsni rezultat | 19 bitova, MSB=18 za E i H |

Bit 0 je LSB. `--input-msb-e/h` i `--sum-msb-e/h` daju ukljucivi indeks
najviseg zadrzanog bita. Alternativno se mogu koristiti stare opcije
`--input-ignore-e/h` i `--sum-ignore-e/h`; nisu dozvoljene obje opcije za
isti prozor. Vrijedi `msb = input_bits - ignored_high_bits - 1`.

`--trim-bits 14` zadrzava 18 bitova. Niskorazinska opcija
`--input-kept-bits 18` bira istu stvar: ta opcija prima stvarnu sirinu TB+4.
Za zadani MSB=17 nema nizih bitova za early rounding, ali izdvajanje X
nakon toga svejedno odbacuje cetiri donja bita. MSB=18 zadrzava bitove 18..1,
pa bit 0 zaokruzuje T prije izdvajanja X. Parametri ne mogu traziti bitove
ispod bita 0. `--sum-kept-bits` dopusta samo vrijednost 19.
Za TB=14 dopusteni ulazni MSB indeksi su 17..26 (ignorira se 0..9 visokih
bitova). Pri promjeni TB treba provjeriti i dovoljnu sirinu akumulatora;
`--sum-width-e/h` omogucuje promjenu, a premala sirina prijavljuje preljev.

### Priprema 27-bitnih podataka

Prema novim uputama konstantu `float -> int` treba odabrati prije stvaranja
zapakiranih ulaza, u Python `unpacker_CEE.py` / njegovu pozivatelju. Povecanje
konstante smanjuje integere. Koristiti fiksnu dokumentiranu konstantu za
uzorak i provjeriti najvece dekodirane vrijednosti za E i H. Python projekt
je zaseban; ovaj C++ paket ga ne mijenja i ne bira konstantu bez ulaznih
fizikalnih podataka.

Promjena te konstante ne mijenja postojeci EMP file. Za ovaj program treba
ponovno generirati EMP u podrzanom PRR rasporedu ili dobiti odgovarajuci
novi uzorak. Testni bounded EMP samo je sinteticka provjera aritmetike.

### Tocna konvencija dekodiranja

Zadrzane su formule iz `Utilities.cpp`, ukljucujuci rekonstrukciju u sredini
intervala za 5E3M i 5E4M. Puna 5E3M/5E4M vrijednost moze zahtijevati 34/35
bitova; 27-bitni raspon se provjerava prije trimminga. Saturacija je izricita dodatna opcija.

Postojece funkcije u `TPGBEDataformat.hh` nisu potpuno identicne: 5E4M tamo
koristi donji rub intervala, a povratni tip je `uint32_t`. One se zato ne
koriste za ovu siroku energetsku referencu. Konvencija je zapisana u `run.json`.
Ovo je implementacija dogovorenog tumacenja uputa, ne neovisna potvrda FW izlaza.

## EMP raspored

Datoteku cita originalni `l1t::demo::read(..., EMPv2)`. Podrzan je PRR raspored
iz izvornog primjera: uzastopni parovi parnog/neparnog linka, sedam valjanih
32-bitnih e-link rijeci po linku. Pocetak/kraj paketa i valjanost provjeravaju se;
nevaljani osmi padding frame, makar pun jedinica, ne ulazi u energiju.
Provjerava se slaganje BX zaglavlja svih ECON paketa.

| ECON u paru | E-link pocetak | Broj e-linkova | Energija za tower obradu |
| --- | ---: | ---: | --- |
| BC9 | 0 | 4 | module sum, 5E3M |
| BC4 | 4 | 2 | module sum, 5E3M |
| STC4A | 6 | 4 | 12 STC-ova, konverzija 4E3M u 5E4M kao Stage1IO |
| STC16 broj 0 | 10 | 2 | 3 STC-a, 5E4M |
| STC16 broj 1 | 12 | 2 | 3 STC-a, 5E4M |

E mapa zato ima `2 * broj_parova` ulaza. H mapa ima `6 * broj_parova` kanala,
svaki sa sest word mjesta. Za svaki par:

| H kanal unutar para | Sadrzaj |
| ---: | --- |
| 0 | STC4A stream 0: STC indeksi 0,2,4,6,8,10 |
| 1 | STC4A stream 1: STC indeksi 1,3,5,7,9,11 |
| 2 | prvi STC16, word 0..2 |
| 3 | neiskoristen slot |
| 4 | drugi STC16, word 0..2 |
| 5 | neiskoristen slot |

Ovo cuva redoslijed streamova iz originalnog unpacker primjera, ali uklanja
njegov nesklad 12 STC-ova naspram sest word mjesta u `oneSize` mapi.
`--stc-order sequential` je eksplicitna alternativa za mape koje ocekuju
STC 0..5 u prvom, a 6..11 u drugom kanalu. Odabir se zapisuje u metapodatke.
Za drukciji FW raspored treba prilagoditi adapter; nije pretpostavljeno da je
svaka moguca EMP datoteka istog formata kao PRR primjer.

Iz izvorne obrade uklonjeno je nuliranje module sumova. Neiskoristeni STC
slotovi imaju zasebnu masku valjanosti; kod `511` u VALJANOM STC-u ostaje stvarna
velika energija i nije tretiran kao padding.

## Usporedba energije

Referentna ulazna energija mjeri se prije eventualne izricito odabrane 27-bitne saturacije. Dodatno se racuna
idealna energija pojedinog pTT-a prema mapi: `sum(decoded_input * k) / 16`.
Ako svaki ulaz ima ukupan udio 16, ukupna mapirana energija jednaka je ulaznoj.
U suprotnom se razlika mapiranja vidi zasebno od gubitka rezanjem.

Izlazni 4E4M kod se ponovno dekodira u sredinu intervala. Stoga mjerenje
ukljucuje i konacnu kvantizaciju. Za `d_input` i `d_sum` odbacenih nizih bitova:

```
output_energy = decoded_4E4M * 2**(d_input + d_sum)
```

Dijeljenje sa 16 vec je provedeno pri formiranju X. Sa zadanim parametrima
`d_input=0`, `d_sum=0`, pa je faktor 1. Jedinice su dekodirani input integeri,
ne kalibrirani GeV. Usporedba pocinje na izlazu EMP unpackera; ne mjeri
gubitak koji se dogodio prije zapisivanja zapakiranih energija u EMP.

### Izlazne datoteke

- `energy.csv`: jedan redak po paketu i podrucju E/H; sirovi i mapirani ulaz,
  medjukoraci, rekonstruirani izlaz, dvije relativne pogreske i svi brojevi
  saturacija. Prva 24 stupca zadrzavaju raspored, uz dodane stupce
  `after_fractions_energy` i `max_decoded_input`. `after_input_window_energy`
  mjeri stanje nakon T, a novi stupac nakon odbacivanja cetiriju bitova za X.
  Referenca nula daje PRAZNO polje relativne pogreske.
- `ptt_E.csv`, `ptt_H.csv`: jedan redak po paketu; pTT kodovi u heksadekadskom
  obliku, po stupcima. Nisu to dekodirane energije.
- `run.json`: parametri (ukljucujuci TB, stvarnu sirinu TB+4 i MSB), definicija X,
  politika za >27 bita, raspored, dekoder i potvrda dovrsenog prolaza.
- Uz `--trace`: `input_trace.csv` i `tower_trace.csv`, svi detalji po ulazu/pTT-u,
  ukljucujuci T, X, odbacena donja cetiri bita i energiju nakon bloka sesnaestina.

Standardni izlaz bez tracea za cijeli prilozeni PRR uzorak zauzima oko 0.5 MiB.
Ako obrada ne uspije, provjeriti poruku i odsutnost uspjesnog `run.json` prije
koristenja djelomicnih izlaza. Statusi su 0 uspjeh, 1 I/O/runtime, 2 konfiguracija.

## Testovi i kontrolni EMP podaci

`make -f Makefile.towers check` pokrece staru aritmeticku regresiju, novu
firmware aritmetiku, EMP integraciju te CLI/CSV provjere. Aritmeticka referenca
u testovima koristi dijeljenje i ostatak, a 4E4M encoder usporedjuje se s
neovisno konstruiranim granicama svih 256 intervala za svih 524288 ulaznih integera.
Provjeravaju se svi 256/512 ulazni kodovi, svi valjani pocetni 18-bitni prozori,
male sirine iscrpno, slucajne sirine do 63, nasumicne ponderirane sume, nosenje
izmedu wordova, promjena skale, nule, pogresne konfiguracije i nevaljane EMP oznake.

Za primjer bez saturacije, generiran C++ testnim programom:

```bash
./EmulTowerPRRTest.exe --input tests/data/tower_emp/low_energy_emp.txt \
  --map-e tests/data/tower_emp/CE_E_test.vh \
  --map-h tests/data/tower_emp/CE_H_test.vh \
  --output output/TowerSumsEMP_low
```

32 paketa, sa zadanim TB=14 i MSB=17, bez saturacija:
E `38656 -> 39024` (+0.951986755%), H `182016 -> 177664` (-2.390998594%).
H energija nakon T ostaje 182016, a nakon izdvajanja X iznosi 178176.
To su sintetski kontrolni podaci, ne fizikalna procjena rezolucije;
novo pravilo ne jamci manju pogresku od prethodne obrade.

Isti poziv s `bounded_saturation_emp.txt` provjerava saturacije prozora i sume,
uz sve ulaze manje od 2^27. `saturation_emp.txt` sadrzi ulaze izvan raspona:
zadana politika mora ga odbiti, a `--input-overflow saturate` omogucuje
kontrolirani stresni prolaz. `zero_emp.txt` provjerava nule. Datoteke i mape
mogu se regenerirati iskljucivo C++ programom:

```bash
./test_tower_emp.exe --write-fixtures tests/data/tower_emp
```

Testovi ukljucuju sve 16 redaka tablice za sve 16384 zadane vrijednosti X,
razlicite TB, slucaj da rounding promijeni gornji dio prije izdvajanja X,
T=31 s k=8/16, granice 27 bita, sum-only saturacije i promjenu energetske skale.
Prilozeni veliki PRR uzorak koristi se za provjeru odbijanja neispravnog raspona
i izricito odabranu stresnu obradu. Time se ne procjenjuje fizikalna rezolucija.

## Datoteke i kompatibilnost

- `TowerSumsFirmware.{h,cpp}`: konfiguracija, zajednicka redukcija, obrada E/H i energetika.
- `TowerEmpReader.{h,cpp}`: originalni EMP citac i provjereni adapter PRR payloada.
- `TowerSums.{h,cpp}`: pristup novoj obradi, provjere parsera mapa, vlasnistvo nad Utilities.
- `EmulTowerPRRTest.cpp`: EMP CLI i zapis rezultata.
- `Utilities.h`: dodan nedostajuci `<cstdint>`; formule u `Utilities.cpp` nisu mijenjane.

Stare metode `emulateCE_E/H` i njihova Python-v3 semantika ostaju dostupne za
regresiju. Novi EMP program izricito poziva `emulateFirmwareCE_E/H`.
Prethodni CLI za Python unpacker direktorije vise nije CLI ovog EMP programa;
stara verzija ostaje u prethodnom Git commitu.
