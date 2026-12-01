# EMP tower sums: saturacija i zaokruzivanje

Implementacija uputa i pojasnjenja od 30. studenoga 2026. Polazna verzija je
`lstolcar/hgcal-tpg-fe`, commit `01c48fff2a4075438b5dea4d225bf66968458425`.

## Pokretanje

Iz korijena repozitorija, uz vec pripremljene DemonstratorTools i HLS ovisnosti:

```bash
make -f Makefile.towers check
./EmulTowerPRRTest.exe
```

I `make EmulTowerPRRTest.exe` sada delegira izgradnju u `Makefile.towers`.
Obrada i aritmeticki testovi su C++; ne otvara se ROOT datoteka. Za ovaj target
nisu potrebni ROOT ni yaml-cpp. Koriste se postojece datoteke
`EMPTools/CMSSWCode/L1Trigger/DemonstratorTools/{interface,src}` i HLS submodul.
Ako one jos nisu instalirane, prvo treba dovrsiti standardno postavljanje repozitorija.

Zadani ulaz je `input/stage1-PRR/EMPSample/rx_summary_60.txt`, a mape su
`input/stage1-PRR/Verilog/CE_{E,H}_dummy_20x30_241217.vh`.
Program obradi svih 128 paketa, 60 parova linkova, 600 E i 600 H pTT-ova po paketu.

```bash
./EmulTowerPRRTest.exe --input input/stage1-PRR/EMPSample/rx_summary_60.txt \
  --output output/TowerSumsEMP

# Detalji samo za prva dva paketa:
./EmulTowerPRRTest.exe --max-bx 2 --trace --output output/TowerSumsEMP_trace

# Primjer promjene prozora:
./EmulTowerPRRTest.exe --input-ignore-e 8 --input-ignore-h 8 \
  --output output/TowerSumsEMP_ignore8
```

`--first-bx` i `--max-bx` biraju pakete po rednom broju, ne po cetverobitnom BX
zaglavlju koje se ponavlja. `--help` prikazuje sve parametre.

## Racunanje

1. Postojeci Utilities dekoderi daju puni `uint64_t`. Vrijednosti `>=2^27`
   prebroje se i saturiraju na `134217727`.
2. Zajednicka funkcija `tower::reduceBits` prima ulaznu sirinu, izlaznu sirinu
   i broj ignoriranih najvisih bitova. Bilo koji bit iznad odabranog prozora
   uzrokuje saturaciju. Inace se dodaje prvi donji odbaceni bit, ako postoji.
   Zbrajanje ima mjesta za dodatni carry bit i rezultat se ponovno saturira.
3. Ulazi se mnoze s cjelobrojnim tezinama 1..16 i zbrajaju BEZ `/16` ili `>>4`.
   E dozvoljava do 6, a H do 25 aktivnih doprinosa po pTT-u. Preuski akumulator
   prijavljuje gresku; nema tihog preljeva C++ tipa ili odbacivanja bitova.
4. Ista funkcija reducira E/H sume u konacni integer.
5. Postojeci 4E4M encoder daje izlazni kod. Saturirani konacni 19-bitni
   rezultat ide izravno u `0xFF`. Saturacija jednog ULAZA sama ne forsira
   izlazni pTT na `0xFF`.

| Prozor | Ulazni bitovi | Izlazni bitovi | Ignorirani visoki | Odbaceni niski |
| --- | ---: | ---: | ---: | ---: |
| Ulaz E/H | 27 | 14 | 9 | 4 |
| Suma E | 21 | 19 | 2 | 0 |
| Suma H | 23 | 19 | 4 | 0 |

Zadani ulazni prozor su bitovi 17..4 (bit 0 je LSB); bit 3 zaokruzuje,
a bitovi 26..18 uzrokuju saturaciju. Mijenjati se mogu parametri funkcije,
pa se iz njih automatski izracuna i skala za izvjestaj o energiji.

### Tocna konvencija dekodiranja

Zadrzane su formule iz `Utilities.cpp`, ukljucujuci rekonstrukciju u sredini
intervala za 5E3M i 5E4M. Puna 5E3M/5E4M vrijednost moze zahtijevati 34/35
bitova; 27-bitna saturacija je zaseban, vidljiv korak.

Postojece funkcije u `TPGBEDataformat.hh` nisu potpuno identicne: 5E4M tamo
koristi donji rub intervala, a povratni tip je `uint32_t`. One se zato ne
koriste za ovu siroku energetsku referencu. Konvencija je zapisana u `run.json`.
Ovo je implementacija dogovorenog privremenog pravila, ne neovisna potvrda FW-a.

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

Referentna ulazna energija mjeri se prije 27-bitne saturacije. Dodatno se racuna
idealna energija pojedinog pTT-a prema mapi: `sum(decoded_input * k) / 16`.
Ako svaki ulaz ima ukupan udio 16, ukupna mapirana energija jednaka je ulaznoj.
U suprotnom se razlika mapiranja vidi zasebno od gubitka rezanjem.

Izlazni 4E4M kod se ponovno dekodira u sredinu intervala. Stoga mjerenje
ukljucuje i konacnu kvantizaciju. Za `d_input` i `d_sum` odbacenih nizih bitova:

```
output_energy = decoded_4E4M * 2**(d_input + d_sum) / 16
```

Sa zadanim parametrima faktor je 1. Jedinice su dekodirani input integeri,
ne kalibrirani GeV. Usporedba pocinje na izlazu EMP unpackera; ne mjeri
gubitak koji se dogodio prije zapisivanja zapakiranih energija u EMP.

### Izlazne datoteke

- `energy.csv`: jedan redak po paketu i podrucju E/H; sirovi i mapirani ulaz,
  medjukoraci, rekonstruirani izlaz, dvije relativne pogreske i svi brojevi
  saturacija. Referenca nula daje PRAZNO polje relativne pogreske.
- `ptt_E.csv`, `ptt_H.csv`: jedan redak po paketu; pTT kodovi u heksadekadskom
  obliku, po stupcima. Nisu to dekodirane energije.
- `run.json`: parametri, raspored, odabir dekodera i potvrda dovrsenog prolaza.
- Uz `--trace`: `input_trace.csv` i `tower_trace.csv`, svi detalji po ulazu/pTT-u.

Standardni izlaz bez tracea za cijeli prilozeni PRR uzorak zauzima oko 0.5 MiB.
Ako obrada ne uspije, provjeriti poruku i odsutnost uspjesnog `run.json` prije
koristenja djelomicnih izlaza. Statusi su 0 uspjeh, 1 I/O/runtime, 2 konfiguracija.

## Testovi i kontrolni EMP podaci

`make -f Makefile.towers check` pokrece staru aritmeticku regresiju, novu
firmware aritmetiku, EMP integraciju te CLI/CSV provjere. Aritmeticka referenca
u testovima koristi dijeljenje i ostatak, a 4E4M encoder usporedjuje se s
neovisno konstruiranim granicama svih 256 intervala za svih 524288 ulaznih integera.
Provjeravaju se svi 256/512 ulazni kodovi, svi valjani pocetni 14-bitni prozori,
male sirine iscrpno, slucajne sirine do 63, nasumicne ponderirane sume, nosenje
izmedu wordova, promjena skale, nule, pogresne konfiguracije i nevaljane EMP oznake.

Za primjer bez saturacije, generiran C++ testnim programom:

```bash
./EmulTowerPRRTest.exe --input tests/data/tower_emp/low_energy_emp.txt \
  --map-e tests/data/tower_emp/CE_E_test.vh \
  --map-h tests/data/tower_emp/CE_H_test.vh \
  --output output/TowerSumsEMP_low
```

32 paketa: ukupno E `38656 -> 39024` (+0.951986755%),
H `182016 -> 184832` (+1.547116737%), bez saturacija.
To su sintetski kontrolni podaci, ne fizikalna procjena rezolucije.

Isti poziv s `saturation_emp.txt` namjerno izaziva saturacije; `zero_emp.txt`
provjerava prazna relativna polja bez dijeljenja s nulom. Te tri datoteke i
mape mogu se regenerirati iskljucivo C++ programom:

```bash
./test_tower_emp.exe --write-fixtures tests/data/tower_emp
```

Prilozeni veliki PRR EMP uzorak sadrzi mnogo vrlo visokih kodova. Zadani uski
prozor zato daje velik gubitak energije (oko -99.98% E i -99.99% H). To nije
kriterij prolaska testa: test provjerava tocnost propisane obrade, dok CSV
pokazuje kvalitetu rekonstrukcije za odabrane podatke i parametre.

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
