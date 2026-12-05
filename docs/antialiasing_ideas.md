# Élsimítás olcsón: kutatási jegyzet

Kutatási jegyzet, 2026-12-05. A kérdés: melyik élsimítás nem visz el (vagy csak kevés) frame-időt az R3DSR-ben.

**Röviden:** a geometriai élekre szűkített, utólagos élsimítás (Humus *GPAA* tech demója alapján) a jó irány.
Egy gyors prototípus a showcase-ben **+0,33 ms (~10%)**, és ebből a pixelmunka elhanyagolható: a költség az élek
kiválogatása. Az FXAA-szerű teljes képes szűrő itt **+3,1 ms (~90%)**, és elmossa a textúrákat.

**Állapot:** beépítve (`r3_mesh_build_edges`, `r3_smooth_mesh_edges`, `r3_smooth_prepared_mesh_edges`). A
showcase-ben **+0,25 ms (~8%)**: 3,27–3,29 → 3,52–3,55 ms, felváltva mérve, 200 frame átlaga. Lásd a végén.

## Mérés (showcase, 480x270, `3309b9c` + prototípus, 7 × 40 frame legjobbja)

| Változat | ms/frame | Érintett pixel | Kép |
|---|---|---|---|
| nincs AA | 3,39 | – | |
| él-AA (GPAA-szerű) | 3,72 (**+0,33**) | 4 348 (a kép 3,4%-a), 1 429 él | a sziluettek és a törésvonalak simák, a textúrák élesek |
| FXAA-szerű (3.11 jellegű, 8 lépéses élvég-keresés) | 6,48 (**+3,1**) | 48 603 (37%) | simít, de a téglák fugái és a normal mapes felületek is elmosódnak |

- Az alapvonal itt `r3_prepare_mesh` + `r3_draw_prepared_mesh` úton rajzol, hogy az élmenet ugyanazokat a
  vertexeket olvashassa. Ezért 3,39 ms és nem 3,3 ms.
- Az él-AA menet önmagában 0,32 ms volt (tízszer ismételve mérve).
- Az első, naiv változat (minden háromszögél, `r3_draw_mesh_wireframe`, újratranszformálással) +1,17 ms volt. A
  különbség az, hogy mely éleket kell egyáltalán megnézni (lásd lent).
- Az FXAA a normal mapes, kontrasztos textúrák miatt drága: a kép 37%-a átmegy a kontraszt-küszöbön, és mindegyikre
  lefut az élvég-keresés. Magasabb küszöbbel olcsóbb lenne, de akkor a valódi élek egy részét is kihagyná.

---

## A javasolt módszer: élsimítás a geometriai éleken (GPAA)

**Forrás:** Emil Persson (Humus) *GPAA – Geometric Post-process Anti-Aliasing* tech demója (2011), és rokona, a
*DEAA – Distance-to-Edge AA* (Malan, *GPU Pro 2*). Az ötlet régebbi: a Nintendo 64 a raszterizáláskor
pixelenkénti lefedettséget tárolt, és a kimeneti egység (VI) csak a nem teljesen fedett, tehát élpixeleket
keverte a szomszédjukkal.

**Az elv:** a kép kész, az élek pontos helye ismert (a háromszögekből). Minden élen végigmegyünk úgy, mint egy
vonalon: oszloponként (meredek élnél soronként) egy pixel, az, amelyiknek a középpontjához az él a legközelebb
van. Ha az él a pixel középpontjától `d` távolságra van a kisebbik tengely mentén (|d| ≤ 0,5), akkor a pixel
dobozából `0,5 − |d|` rész esik az él túloldalára. A pixelt ennyivel keverjük az él túloldalán lévő szomszédjával.
Ez a dobozszűrő pontos értéke egyenes élre, és csak egy pixelt kell írni oszloponként.

**Miért illik az R3DSR-hez:** szinte minden darabja megvan.
- A `draw_clip_line` oszloponként már kiszámolja a pontos `minor` koordinátát. A `d = minor - n - 0,5` ebből
  ingyen jön.
- A wireframe mélységtesztje (`edge_face`, a háromszög síkja a pixel középpontjában) pontosan azt dönti el, hogy az
  él látszik-e. Takarásban lévő él nem kever.
- A `r3_mesh_build_adjacency` megadja, melyik élen melyik háromszög a szomszéd.
- A `r3_prepare_mesh` vertexei a menetben újra felhasználhatók, nincs második transzformálás.

**Melyik éleken kell lefutnia** (ezen múlik a költség):
- **kihagyható:** két egysíkú háromszög közös éle (a felosztott pályafelületek belseje). Előre kiszámolható.
- **kihagyható, ha nem sziluett:** két háromszög közös éle, ha ugyanazt a két vertexet használják (sima felület,
  pl. Suzanne). Ott a szín folytonos, csak akkor van lépcső, ha az egyik háromszög hátat fordít.
- **kell:** a törésvonal (nem egysíkú, külön vertexekkel), a háló széle (nincs szomszéd), és a sziluett.

A prototípusban ez a három szabály 1 429 élre szűkítette a showcase-t a ~20 ezerből.

**Költség:** a pixelmunka 4 348 keverés (a kép 3,4%-a), ez ~0,02 ms. A maradék ~0,3 ms az élek kiválogatása: a
~7 ezer háromszög bejárása, a hátlap-teszt, élenként a vágás és a vetítés, és a háromszögsíkok (`triangle_face`,
4 osztás). A prototípus még háromszögenként megy végig a hálón. Egy előre épített **éllista** (csak a „kell” és a
„sziluett lehet” élek, a két háromszög indexével, pl. `r3_mesh_build_edges`) ezt várhatóan a felére viszi. Ez
becslés, nincs megmérve.

**Mikor fusson:** az átlátszatlan rész és az árnyékok után (`r3_apply_shadows`), a részecskék és az áttetsző
hálók előtt. Így az üveg és a füst nem kever, és a sprite-ok sem mosódnak el.

**Kimenet:** [közelítő]. A kép változik, de csak az élek mentén. A textúrák, a normal map és a HUD érintetlen.

### Nyitott kérdések, mielőtt beépülne

1. **Sávok (`r3_set_band`):** a pixel a szomszédját olvassa, ami a sáv határán egy másik szál sávjában lehet, és az
   a szál közben még rajzolhat. Megoldás: korlát (barrier) az élmenet előtt, vagy a sávhatár sorában a szomszéd
   olvasása csak a saját sávon belül. Ma az R3DSR ígérete, hogy sávokban bájtra ugyanaz a kép jön ki, mint egy
   szálon. Ezt meg kell tartani.
2. **Egymáshoz közeli élek:** a keverés helyben történik, ezért ha két él egy pixelen belül van, a második már a
   kevert szomszédot olvassa. A Humus-demó ezért egy másolatból olvas. A prototípusban ez nem látszott, de a
   sávos azonosság miatt a sorrendnek rögzítettnek kell lennie.
3. **Két háló közös éle:** a fal és a padló külön hálóban van (más textúra), ezért mindkettő megrajzolja a
   közös élt, és az kétszer keveredik. Kicsit erősebb lesz a simítás. Megoldás lehet, hogy csak az egyik oldal
   rajzolja (pl. az, amelyik háromszögsíkja közelebb van a pixelhez).
4. **Az alpha-cut textúrák (a rács) szélei** nem geometriai élek, ezeket ez a módszer nem simítja. Ott a mipmap
   lefedettség-megtartása (`alpha_cut` a `r3_texture_build_mips`-ben) dolgozik.
5. **Vékony, pixelnél keskenyebb tárgyak** (drót, távoli rúd): a GPAA csak a meglévő pixeleket keveri, ami nem
   rajzolódott ki, azt nem hozza vissza.

---

## Amit megnéztem, de nem ajánlok

| Módszer | Forrás | Miért nem |
|---|---|---|
| FXAA | Timothy Lottes, NVIDIA, 2009–2011 | mérve +3,1 ms; a textúrákat is mossa, mert csak a színt látja |
| MLAA | Alexander Reshetov, Intel, 2009 (eredetileg CPU-ra, a PS3-on SPU-n futott) | ugyanaz a probléma: teljes képes élkeresés a színen; a mintázat-felismerés pixelenként drágább, mint az FXAA |
| SMAA, CMAA2 | Jimenez és mtsai. 2012; Intel 2014/2018 | jobb minőség, mint az FXAA, de több menet és keresőtábla; CPU-n, 565-ön a detektálás itt is a kép nagy részén lefut |
| Mélységalapú élkeresés + FXAA csak ott | – | a mélység a sziluetteket megtalálja, a törésvonalakat (fal–padló sarok) nem; a teljes kép átnézése ~130 ezer pixel, akkor is, ha alig van él |
| Szuper-mintavétel (SSAA), MSAA | – | 2–4× pixelmunka, a `shaded_span` amúgy is a frame ~40%-a |
| Időbeli (TAA): kamera-jitter + előző frame | – | olcsó (egy keverés pixelenként), de mozgó kamerával reprojekció kell, különben szellemkép; 565-ben az ismételt keverés sávosodik; álló kamerán viszont ingyen szuper-mintavétel |
| Kimeneti nagyítás simítással (Scale2x/EPX, xBR) | emulátorok | ha a platform úgyis 2×-esen nagyít (a README képei is), ez a másolásnál olcsó, de stílust vált (lekerekít), nem élsimítás |

---

## Eredmény (2026-12-05): beépítve

**API:**
- `r3_mesh_edge` és két új mező a `r3_mesh` végén (`edges`, `edge_count`; NULL = nincs mit simítani, a régi
  hálók úgy maradnak, ahogy voltak).
- `r3_mesh_build_edges(mesh, edges)`: egyszeri előszámítás az adjacency-ből. Kihagyja az egysíkú közös éleket,
  és `smooth`-nak jelöli azt, ahol a két háromszög normáljai az él két végén azonosak.
- `r3_smooth_mesh_edges(ctx, mesh, model, source)` és `r3_smooth_prepared_mesh_edges(ctx, mesh, vertices, source)`.

**A nyitott kérdések megoldása:**
1. **Sávok:** minden keverés a `source`-ból olvas, ami a hívó másolata a frame-ről az átlátszatlan rész után. Sávokban
   minden sáv a saját sorait másolja, a szálak bevárják egymást, utána simít mindegyik. A cél-pixelt csak a saját
   sávja írja, ugyanabban a sorrendben, ezért a kép bájtra ugyanaz, mint egy szálon. A `tests/test_bands.c` ezt
   ellenőrzi, a sávokat két fázisban rajzolva (előbb mind az átlátszatlan részt, aztán mind a többit).
2. **Egymáshoz közeli élek:** a `source` miatt minden keverés az eredeti színekből számol. Ha két él ugyanazt a
   pixelt keveri, az utolsó nyer, és ez determinisztikus.
3. **Két háló közös éle:** ugyanaz az él a `source`-ból kétszer ugyanazt az eredményt adja, tehát nincs dupla
   keverés. `NULL` source-szal (nincs másolat, kevesebb memória) dupla, ezt a fejléc leírja.
4. **Holtverseny:** ha az él pontosan pixelközépen megy át (pl. 45 fokos él sarokból sarokba), a kitöltés
   holtverseny-szabálya dönti el, melyik oldalé a pixel. Ilyenkor az a szomszéd a keverés párja, amelyik nem
   olyan színű, mint a pixel. Ezt a teszt találta meg: egy összehajtott háló sziluettjén eredetileg 1 pixel
   változott a várt ~30 helyett.

**Teljesítmény:** az első beépített változat +0,45 ms volt, mert a hálónak minden vertexét transzformálta, csak hogy
eldöntse, mely háromszögek néznek a kamera felé. A végleges változat a háló saját terében dönt (a kamera helye a
háló terébe visszaszámolva, egy skaláris szorzat háromszögenként), és csak a ténylegesen rajzolt élek vertexeit
transzformálja: **+0,25 ms**. A showcase-ben a pálya 1 012 élet ad, Suzanne 4 595-öt (ezek többsége sima, csak a
sziluett rajzolódik). Az élre merőlegesen álló háromszögeket a két változat (saját tér, illetve előkészített
vertexek) eltérően ítélheti meg. Ez legfeljebb egy-egy él simításán változtat.

**Tesztek:**
- `tests/test_lines.c`: kézzel számolt lefedettség egy függőleges élen (40,25 → 1/4, 40,75 → 3/4, pixelhatáron
  semmi). Takart él nem kever. A `source`-szal kétszer simítva ugyanaz, `NULL`-lal kétszer kever. Hátlap és él
  nélküli háló nem változtat. A kocka 12 éle (36 adjacency nélkül). Egy hajtás sima éle sziluettként simul.
- `tests/test_bands.c`: a kocka és a padló élei simítva (115 pixel), minden sávfelosztásban bájtra azonos.

**Ami maradt:** a Win32 demóban még nincs kapcsoló hozzá, és a `docs/manual` PDF-je nem írja le.
