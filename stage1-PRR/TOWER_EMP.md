# EMP tower sums: early trimming TB+4 i sesnaestine

Aritmetika je 18. prosinca 2026. uskladjena s komentarima u
`tests/data/tower_vfin/parameters_3_E_vFin.vh`. Svaki doprinos sada je
`(T*k)>>4`, gdje je T rezultat ranog trimminga sirine TB+4.
Za T=31 i k=8 doprinos je 15; prethodna verzija `k*(T>>4)` davala je 8.
Samostalni binarni E/H program i tocne postavke nalaze se u [TOWER_VFIN.md](TOWER_VFIN.md).
EMP ulazni raspored nije promijenjen. EMP program sada ucitava zasebne E/H
parametre opcijama `--parameters-e` i `--parameters-h`. Bez tih datoteka
zadrzava stare rucne/zadane prozore TB=14. Oba ulazna programa koriste isti
parser `.vh` parametara i istu zajednicku aritmetiku.

## Pokretanje

Preporuceni brzi pocetak je u [glavnom README-u](../README.md#stage-1-tower-sums-quick-start).
Uz vec pripremljene EMP/HLS ovisnosti mali primjer s neovisnim E/H parametrima je:

```bash
make -f Makefile.towers EmulTowerPRRTest.exe
./EmulTowerPRRTest.exe --input tests/data/tower_emp/low_energy_emp.txt \
  --map-e tests/data/tower_emp/CE_E_test.vh \
  --map-h tests/data/tower_emp/CE_H_vfin_test.vh \
  --parameters-e tests/data/tower_emp/parameters_E_vfin_test.vh \
  --parameters-h tests/data/tower_emp/parameters_H_vfin_test.vh \
  --output output/EMP_demo
```

Obje datoteke parametara daju se zajedno. Dimenzije se provjeravaju prema
mapama i broju parova EMP linkova. E ima 2 ulaza po paru; H ima 6 pojedinacnih
kanala po paru, odnosno 3 double streama, sa sest word mjesta po kanalu.
Svaka mapa mora imati broj izlaza naveden u svojoj datoteci parametara.

Datoteke odredjuju sve bitne prozore. Ne mogu se kombinirati s rucnim bitnim
opcijama kao `--trim-bits`, `--input-msb-e` ili `--sum-width-h`; konflikt je greska.
Zadana 27-bitna politika uz datoteke je `saturate`, prema vFin dekoderu.
Eksplicitni `--input-overflow reject` moze se koristiti za strogu dijagnostiku.
Redoslijed opcija ne mijenja pravilo prioriteta. `--first-bx`, `--max-bx`,
`--trace` i `--stc-order` i dalje se mogu koristiti uz parametre.

Mala H testna mapa ima koeficijente 8/16 i maksimalnu sumu udjela 9,
pa odgovara H sirini 15+4+4=23 bita. Stara `CE_H_test.vh` mapa ima sumu
udjela 18, pa za TB=15 zahtijeva siri akumulator. Male i pune mape/parametri
zato nisu medjusobno zamjenjivi samo na osnovi slicnog imena.

Za pune mape uz originalni EMP primjer od 60 parova koriste se
`tests/data/tower_vfin/parameters_3_E_vFin.vh` i
`tests/data/tower_vfin/parameters_3_H_vFin.vh`, uz istoimene pune CE-E/H mape.
Time se u jednom prolazu dobiju E TB=18 i H TB=15, uz izlazne skale 512 i 4096.

Sljedeci primjeri bez datoteka parametara koriste zadrzani rucni/zadani nacin.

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
ali sadrzi vrijednosti vece od 27 bita. Bez datoteka parametara zadana ga provjera odbija.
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
   biti <=134217727 ili se saturira na tu granicu prema odabranoj politici.
   U rucnom nacinu zadana politika `--input-overflow reject` prijavljuje
   podrucje, indeks i vrijednost neispravnog ulaza. Nema tihog skaliranja.
   Uz datoteke parametara zadana je vFin 27-bitna saturacija.
   Politika se uvijek zapisuje u `run.json`.
2. Early trimming zadrzava **TB+4** bitova. Zajednicka `tower::reduceBits`
   provjerava visoke bitove, saturira na sve jedinice ili dodaje prvi donji
   odbaceni bit. Ako zaokruzivanje prenese jedinicu izvan sirine, saturira.
3. Cetiri razlomljena bita ostaju u T tijekom mnozenja. Ako prozor zadire
   ispod dekodiranog bita 0, do cetiri nedostajuca bita popunjavaju se nulama.
4. `tower::sixteenths(T,k)` racuna `(T*k)>>4`, za k=1..16. Proizvod se
   provjerava u `uint64_t`, zatim se odbacuju njegova cetiri donja bita,
   bez dodatnog zaokruzivanja u tom koraku. E dozvoljava do 6, H do 25
   doprinosa. Za svaku mapu provjerava se da najveca moguca ponderirana suma
   stane u akumulator, cak i ako trenutni testni ulazi imaju malu energiju.
5. Ista funkcija za saturaciju i zaokruzivanje reducira sumu na **tocno 19 bita**.
   Zasebni MSB parametri odredjuju prozor. Zavrsno skracivanje nema dodatna 4 bita.
6. Zadrzan je postojeci zavrsni 4E4M encoder. Saturirani konacni 19-bitni
   rezultat daje `0xFF`. Saturacija ulaza sama ne forsira konacni `0xFF`.

| Korak | Rucni/zadani nacin bez datoteka parametara |
| --- | --- |
| Dekodirani ulaz | 27 bita, provjera prije obrade |
| TB | 14 |
| Early trimming T | TB+4 = 18 bitova, MSB=17, bitovi 17..0 |
| Prosireni registar | TB+8 = 22 bita, cetiri vodece nule |
| Pojedinacni doprinos | (T*k)>>4; najvise 18 bitova |
| E/H akumulator | 21 / 23 bita |
| Zavrsni rezultat | 19 bitova, MSB=18 za E i H |

Bit 0 je LSB. `--input-msb-e/h` i `--sum-msb-e/h` daju ukljucivi indeks
najviseg zadrzanog bita. Alternativno se mogu koristiti stare opcije
`--input-ignore-e/h` i `--sum-ignore-e/h`; nisu dozvoljene obje opcije za
isti prozor. Vrijedi `msb = input_bits - ignored_high_bits - 1`.

`--trim-bits 14` zadrzava 18 bitova. Niskorazinska opcija
`--input-kept-bits 18` bira istu stvar: ta opcija prima stvarnu sirinu TB+4.
Za zadani MSB=17 nema nizih bitova za early rounding. MSB=18 zadrzava
bitove 18..1, pa bit 0 zaokruzuje T prije mnozenja. Prozor smije ici do
cetiri bita ispod bita 0; ti se bitovi popunjavaju nulama.
`--sum-kept-bits` dopusta samo vrijednost 19. Za TB=14 ulazni MSB moze biti
13..26 (ignorira se 0..13 visokih bitova). Pri promjeni TB treba prilagoditi
sirinu akumulatora; provjerava se raspon koji zahtijevaju koeficijenti mape.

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
Novi CE-E program sam racuna izlaze iz binarnih ulaza; usporedba s vanjskim rezultatima izvodi se zasebno. Za CE-H u ovom paketu nije dostavljen novi vFin binarni vektor.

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

Dijeljenje sa 16 vec je provedeno nakon svakog mnozenja T*k. Sa zadanim parametrima
`d_input=0`, `d_sum=0`, pa je faktor 1. Jedinice su dekodirani input integeri,
ne kalibrirani GeV. Usporedba pocinje na izlazu EMP unpackera; ne mjeri
gubitak koji se dogodio prije zapisivanja zapakiranih energija u EMP.

### Izlazne datoteke

- `energy.csv`: jedan redak po paketu i podrucju E/H; sirovi i mapirani ulaz,
  medjukoraci, rekonstruirani izlaz, dvije relativne pogreske i svi brojevi
  saturacija. Prva 24 stupca zadrzavaju raspored, uz dodane stupce
  `after_fractions_energy` i `max_decoded_input`. `after_input_window_energy`
  mjeri stanje nakon T, a novi stupac nakon blokova (T*k)>>4.
  Referenca nula daje PRAZNO polje relativne pogreske.
- `ptt_E.csv`, `ptt_H.csv`: jedan redak po paketu; pTT kodovi u heksadekadskom
  obliku, po stupcima. Nisu to dekodirane energije.
- `run.json`: parametri (ukljucujuci TB, stvarnu sirinu TB+4 i MSB), pravilo mnozenja,
  politika za >27 bita, raspored, dekoder i potvrda dovrsenog prolaza.
  `configuration_source` razlikuje datoteke od rucnih/zadanih postavki;
  `parameters_e/h` daju putanje, a `output_scale_e/h` stvarne energetske skale.
- Uz `--trace`: `input_trace.csv` i `tower_trace.csv`, svi detalji po ulazu/pTT-u,
  ukljucujuci T, njegov integer dio i donja cetiri razlomljena bita te energiju nakon bloka sesnaestina.

Standardni izlaz bez tracea za cijeli prilozeni PRR uzorak zauzima oko 0.5 MiB.
Ako obrada ne uspije, provjeriti poruku i odsutnost uspjesnog `run.json` prije
koristenja djelomicnih izlaza. Statusi su 0 uspjeh, 1 I/O/runtime, 2 konfiguracija.

## Testovi i kontrolni EMP podaci

`make -f Makefile.towers check` pokrece jedinstvenu tower aritmetiku,
EMP integraciju te CLI/CSV provjere. Aritmeticka referenca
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
E `38656 -> 39024` (+0.951986755%), H `182016 -> 182784` (+0.421940928%).
Promijenjen je redoslijed mnozenja i odbacivanja razlomljenih bitova.
To su sintetski kontrolni podaci, ne fizikalna procjena rezolucije;
novo pravilo ne jamci manju pogresku od prethodne obrade.

Isti poziv s `bounded_saturation_emp.txt` provjerava saturacije prozora i sume,
uz sve ulaze manje od 2^27. `saturation_emp.txt` sadrzi ulaze izvan raspona:
zadana politika rucnog nacina mora ga odbiti, a `--input-overflow saturate` omogucuje
kontrolirani stresni prolaz. `zero_emp.txt` provjerava nule. Datoteke i mape
mogu se regenerirati iskljucivo C++ programom:

```bash
./test_tower_emp.exe --write-fixtures tests/data/tower_emp
```

Testovi ukljucuju svih 16 koeficijenata za sve 262144 zadane vrijednosti T,
razlicite TB i zero padding te rounding prije mnozenja,
T=31 s k=8/16, granice 27 bita, sum-only saturacije i promjenu energetske skale.
Prilozeni veliki PRR uzorak koristi se za provjeru odbijanja neispravnog raspona
i izricito odabranu stresnu obradu. Time se ne procjenjuje fizikalna rezolucija.
CLI testovi dodatno provjeravaju ucitavanje zasebnih E/H datoteka, konflikt
s rucnim postavkama, dimenzije, redoslijed argumenata, politiku preljeva i
bitno slaganje oba ulazna programa na istim dekodiranim EMP energijama.

## Datoteke i kompatibilnost

- `TowerSums.cpp`: parser mapa i jedina implementacija redukcije, obrade E/H i energetike.
- `TowerSums.h`: konfiguracija, rezultati i javne metode `emulateCE_E/H`.
- `TowerEmpReader.{h,cpp}`: originalni EMP citac i provjereni adapter PRR payloada.
- `EmulTowerPRRTest.cpp`: EMP CLI i zapis rezultata.
- `Utilities.h`: dodan nedostajuci `<cstdint>`; formule u `Utilities.cpp` nisu mijenjane.

EMP i binarni program pozivaju iste metode `emulateCE_E/H` u `TowerSums.cpp`.
One primaju `tower::Config` i vracaju `tower::Result`. Stara Python-v3 aritmetika
i zasebne `TowerSumsFirmware` datoteke uklonjene su uz sigurnosnu kopiju pri instalaciji.
`TowerPreEmulTest.exe` sada je drugo izvrsno ime istog binarnog CLI programa;
stari batch izvor vise se ne koristi.
Prethodni CLI za Python unpacker direktorije vise nije CLI ovog EMP programa;
stara verzija ostaje u prethodnom Git commitu.
