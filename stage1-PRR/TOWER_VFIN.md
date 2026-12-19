# Samostalno CE-E / CE-H vFin racunanje

Za odabrano podrucje program cita samo tri datoteke. Za E to su:

- `inputs_E_PRR_fullTest_max27b_9b_5e3m.txt`: binarne ulazne kodove;
- `parameters_3_E_vFin.vh`: broj ulaza/izlaza i parametre bitnih prozora;
- `CE_E_dummy_20x30_241217.vh`: indekse doprinosa i koeficijente k/16.

Njihove izvorne kopije nalaze se u `tests/data/tower_vfin/`.
Program ne cita ocekivane rezultate. Oni se ne isporucuju u ovom paketu.
Svaki rezultat nastaje dekodiranjem, rezanjem, mnozenjem, zbrajanjem i pakiranjem.

## Pokretanje

Iz korijena `hgcal-tpg-fe`:

```bash
make -f Makefile.towers EmulTowerVFinTest.exe
./EmulTowerVFinTest.exe \
  --input tests/data/tower_vfin/inputs_E_PRR_fullTest_max27b_9b_5e3m.txt \
  --parameters tests/data/tower_vfin/parameters_3_E_vFin.vh \
  --map tests/data/tower_vfin/CE_E_dummy_20x30_241217.vh \
  --output output/TowerSumsVFin_CPP
```

Zadane E putanje su iste kao gore, pa je dovoljan i `./EmulTowerVFinTest.exe`.
Za druge ulaze koristi `--input FILE`. Broj ulaza mora odgovarati parametrima
i mapi. Program prihvaca svaki 8-bitni 5E3M kod, ili devet bitova s pocetnom
nulom. Komentari `// ulaz N` dopusteni su. Neispravan format prijavljuje gresku.
Novi program treba samo C++17; ne trebaju ROOT, Python niti EMP/HLS biblioteke.
Postojeci EMP program `EmulTowerPRRTest.exe` i dalje prima EMP datoteke.
On sada moze ucitati oba profila u istom prolazu pomocu `--parameters-e FILE`
i `--parameters-h FILE`. Obje opcije daju se zajedno uz odgovarajuce EMP mape;
primjeri su u [glavnom README-u](../README.md#stage-1-tower-sums-quick-start).

## CE-H

```bash
./EmulTowerVFinTest.exe --region H --output output/TowerSumsVFin_CPP_H
```

Za H program cita samo:

- `inputs_H_PRR_fullTest_max27b.txt`;
- `parameters_3_H_vFin.vh`;
- `CE_H_dummy_20x30_241217.vh`.

Putanje su zadane u istom direktoriju `tests/data/tower_vfin/` i mogu se
promijeniti opcijama `--input`, `--parameters`, `--map` ili `--data-dir`.
Sve tri izvorne H datoteke preuzete su bez izmjene bajtova.

`NUM_DOUBLESTREAMS_IN_H=180` oznacava 180 dvostrukih streamova, odnosno
360 pojedinacnih kanala u mapi i ulaznoj datoteci. Svaki redak ima sest
devetbitnih 5E4M rijeci, redom word=0..5. Tako se obradi svih 2160 kodova.
Program provjerava broj redaka i rijeci te svaki binarni zapis.
Interni raspored je `[word][channel]`, a trag ima indeks `channel*6+word`.
Ne preskacu se kodovi 511: u ovom binarnom formatu to je valjan veliki kod,
koji se dekodira i po potrebi saturira na 27 bita.

### Stvarne H deklaracije i stari komentari

U dostavljenom H fajlu dio komentara opisuje starije postavke, medju ostalim
TB=14, 22-bitnu sumu i izlaznu skalu 1/4. Program uzima stvarne deklaracije:

| Parametar | Vrijednost |
| --- | ---: |
| NUM_DECODED_INT_BITS_H | 27 |
| NUM_TRIM_BITS_H | 15 |
| TOTAL_SUM_BITS_H | 15+4 = 19 |
| IN_IGNORE_MSB_H | 0 |
| OUT_IGNORE_MSB_H | 0 |

Zato ulazni prozor ima 19 bitova [26:8], uz rounding bitom 7. Suma ima
23 bita; uzima [22:4], uz rounding bitom 3. Izlazna skala je 2^(8+4)=4096
jedinica dekodiranog ulaznog integera. Najveca suma koeficijenata u mapi
je 133/16, pa ova sirina akumulatora pokriva sve valjane ulazne kodove.
Dekodiranje koristi postojeci `Utilities::unpack5e4mToInt`, ukljucujuci
rekonstrukciju sredine intervala i racunanje u `uint64_t` prije 27-bitne saturacije.

## Izlazne datoteke

| C++ izlaz | Sadrzaj svakog retka |
| --- | --- |
| `rezultati_E_cpp_integer.txt` | Zavrsni 19-bitni integer, decimalno |
| `rezultati_E_cpp_integer_bin.txt` | Isti integer, 19 binarnih bitova |
| `rezultati_E_cpp.txt` | Kodirana 4E4M rijec, decimalno |
| `rezultati_E_cpp_4e4m.txt` | Isti kod kao `eeee_mmmm` |

Redak 1 pripada pTT-u 0, redak 2 pTT-u 1 itd. Broj redaka dolazi iz parametara
i mape; nije fiksiran na 600 u algoritmu. `run.json` zapisuje koristene parametre,
skaliranje, broj ulaza/izlaza i saturacije. Opcija `--trace` dodaje
`input_trace.csv` i `tower_trace.csv` s medjukoracima racunanja.
Izlazni direktorij mora se razlikovati od direktorija izvornih ulaznih datoteka.

Za H nazivi su `rezultati_H_cpp_integer.txt`, `rezultati_H_cpp_integer_bin.txt`,
`rezultati_H_cpp.txt` i `rezultati_H_cpp_4e4m.txt`; formati su isti kao za E.
Opcija `--trace` dodaje kanal i word za svaku ulaznu vrijednost. `run.json`
zapisuje podrucje, broj double streamova, kanala i rijeci, koristene prozore,
skalu te sve brojeve saturacija.

U H mapi samo 1049 od 2160 mjesta ima nenulti ukupni udio; svako od tih
1049 mjesta ima ukupni udio 16/16. Ostalih 1111 mjesta ne doprinosi nijednom
pTT-u, sto se vidi kao `unmapped_inputs` i `total_weight=0` u tragu. Zbog toga
za energetsku provjeru treba gledati mapiranu energiju, ne zbroj svih 2160 mjesta.

## Aritmetika

Jedina implementacija racunanja nalazi se u `TPGStage1Emulation/TowerSums.cpp`.
Javne metode su `TowerSums::emulateCE_E/H(packed, mapping, config, valid)`;
`valid` je neobavezna maska ulaza. Binarni i EMP program koriste taj isti put.
Konfiguracija i rezultati deklarirani su u `TowerSums.h`.

1. 5E3M se dekodira u `uint64_t`. Vrijednosti iznad 27 bita saturiraju na
   134217727, kako navodi opis `float_5e3m_to_int(vFin)`; ulazi se ne izbacuju.
2. Ulazni prozor zadrzava TB+4 bita. Zanemareni visoki bitovi uzrokuju saturaciju;
   prvi odbaceni niski bit sluzi za rounding, uz provjeru carryja. Nedostajuci
   donji razlomljeni bitovi dopunjavaju se nulama.
3. Svaki doprinos je `(T*k)>>4`, za k=1..16. Mnozenje koristi sve bitove T,
   a nakon toga se odbacuju cetiri donja bita proizvoda.
4. Doprinosi se zbrajaju. Dovoljna sirina akumulatora provjerava se na osnovi
   najvecih mogucih doprinosa za zadanu mapu; premala sirina prijavljuje gresku.
5. Suma se reducira na 19 bita sa saturacijom i roundingom te kodira u 4E4M.

Parametri nisu podeseni prema izlaznim rezultatima. Citaju se iz `.vh` datoteke.
U dostavljenoj datoteci TB=18, pa ulazni prozor ima 22 bita [26:5], uz rounding
bitom 4; suma ima 23 bita, uzima [22:4] i zaokruzuje bitom 3.
Raspakirana izlazna vrijednost ima skalu 512 jedinica dekodiranog ulaznog integera.

## Provjere opceg racunanja

```bash
make -f Makefile.towers check-vfin
```

Testovi racunaju ocekivanja iz aritmetike. Pokrivaju svih 256 E i 512 H kodova,
svih 16 koeficijenata, dodatne nasumicne vektore, nule, maksimalne kodove,
27-bitnu saturaciju, visoke bitove, rounding, zero padding i premalen akumulator.
Posebno se provjerava drugi broj ulaza/izlaza te neovisnost o bilo kojim
datotekama pod imenima prethodno dostavljenih rezultata.
To je pokrivenost testovima, ne iscrpna provjera svih kombinacija svih kanala.

Za puni skup prethodnih aritmetickih i EMP testova: `make -f Makefile.towers check`.
E i H koriste istu zajednicku aritmetiku. Testovi H dodatno pokrivaju raspored
kanala i wordova, 64 dodatna vektora i druga dva kanala po double streamu.
Usporedbu s krajnjim izlazima korisnik radi zasebno.
